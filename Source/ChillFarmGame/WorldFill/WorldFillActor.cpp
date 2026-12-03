#include "WorldFillActor.h"

#include "PCGWorldFillCommon.h"
#include "PCGWorldFillNodes.h"
#include "TileGridLayout.h"
#include "WorldFillSettings.h"

#include "Components/BoxComponent.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "Engine/CollisionProfile.h"
#include "InstanceDataPackers/PCGInstanceDataPackerByAttribute.h"
#include "MeshSelectors/PCGMeshSelectorByAttribute.h"
#include "Math/GenericOctree.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGPin.h"
#include "RuntimeGen/SchedulingPolicies/PCGSchedulingPolicyDistanceAndDirection.h"
#include "Subsystems/PCGSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldFill, Log, All);


namespace WorldFillActorPrivate
{
	// Sets a property PCG keeps protected (graph and radii settings an editor would set by hand).
	template <typename T>
	void SetProperty(UStruct* InStruct, void* InContainer, FName InName, const T& InValue)
	{
		const FProperty* Property = InStruct->FindPropertyByName(InName);
		if (!ensureMsgf(Property, TEXT("PCG property %s not found on %s"), *InName.ToString(), *InStruct->GetName())) return;

		if constexpr (std::is_same_v<T, bool>)
		{
			CastFieldChecked<FBoolProperty>(Property)->SetPropertyValue_InContainer(InContainer, InValue);
		}
		else
		{
			*Property->ContainerPtrToValuePtr<T>(InContainer) = InValue;
		}
	}

	// A graph that generates on CellSize cells (hierarchical generation, 2D grid).
	UPCGGraph* NewGraph(UObject& InOuter, FName InName)
	{
		auto* Graph = NewObject<UPCGGraph>(&InOuter, InName, RF_Transient);
		SetProperty(UPCGGraph::StaticClass(), Graph, TEXT("bUseHierarchicalGeneration"), true);
		SetProperty(UPCGGraph::StaticClass(), Graph, TEXT("HiGenGridSize"), EPCGHiGenGrid::Grid32);
		static_assert(AWorldFillActor::CellSize == 3200.0, "HiGenGridSize above must match CellSize");
		return Graph;
	}

	// A spawner that takes the mesh (and the material override, when InMaterialAttribute is set) from
	// point attributes. The Wind attribute becomes per-instance custom data 0, M_ToonProp's sway amount;
	// beyond InSwayDistance instances stop swaying.
	UPCGNode* AddSpawner(UPCGGraph& InGraph, FName InCollisionProfile, float InCullDistance, float InSwayDistance, FName InMaterialAttribute)
	{
		UPCGSettings* DefaultSettings = nullptr;
		UPCGNode* Node = InGraph.AddNodeOfType(UPCGStaticMeshSpawnerSettings::StaticClass(), DefaultSettings);
		auto* Spawner = CastChecked<UPCGStaticMeshSpawnerSettings>(DefaultSettings);
		Spawner->SetMeshSelectorType(UPCGMeshSelectorByAttribute::StaticClass());

		auto* Selector = CastChecked<UPCGMeshSelectorByAttribute>(Spawner->MeshSelectorParameters);
		Selector->AttributeName = WorldFillAttributes::Mesh;
		if (!InMaterialAttribute.IsNone())
		{
			Selector->bUseAttributeMaterialOverrides = true;
			Selector->MaterialOverrideAttributes = { InMaterialAttribute };
		}

		Spawner->SetInstancePackerType(UPCGInstanceDataPackerByAttribute::StaticClass());
		auto* Packer = CastChecked<UPCGInstanceDataPackerByAttribute>(Spawner->InstanceDataPackerParameters);
		Packer->AttributeSelectors.AddDefaulted_GetRef().SetAttributeName(WorldFillAttributes::Wind);

		FPCGSoftISMComponentDescriptor& Descriptor = Selector->TemplateDescriptor;
		Descriptor.bUseDefaultCollision = false;
		Descriptor.BodyInstance.SetCollisionProfileName(InCollisionProfile);
		Descriptor.bCanEverAffectNavigation = false;
		Descriptor.InstanceEndCullDistance = FMath::RoundToInt32(InCullDistance);
		// Swaying instances also redraw their virtual shadow pages every frame, so far ones keep still.
		Descriptor.WorldPositionOffsetDisableDistance = FMath::RoundToInt32(InSwayDistance);
		return Node;
	}

	// The box around one tile's centre, small enough to touch only the cell that draws the tile.
	FBoxCenterAndExtent TileProbe(const FVector& InTileOrigin, double InTileSize, const FIntPoint& InTile)
	{
		const FVector Center(InTileOrigin.X + (InTile.X + 0.5) * InTileSize, InTileOrigin.Y + (InTile.Y + 0.5) * InTileSize, 0.0);
		return FBoxCenterAndExtent(Center, FVector(1.0, 1.0, UE_LARGE_WORLD_MAX));
	}
}


AWorldFillActor::AWorldFillActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetCanEverAffectNavigation(false);
	Area->SetHiddenInGame(true);
	// Moved onto each new map (FitToMap).
	Area->SetMobility(EComponentMobility::Movable);
	RootComponent = Area;
}

void AWorldFillActor::Setup(const UWorldFillSettings& InSettings)
{
	if (ResourcesComponent) return;

	ResourcesComponent = MakeComponent(TEXT("ResourcesPCG"), BuildResourcesGraph(*this, InSettings.ResourceCullDistance, InSettings.ResourceSwayDistance), InSettings.ResourceRadius);
	DecorationComponent = MakeComponent(TEXT("DecorationPCG"), BuildDecorationGraph(*this, InSettings.DecorationCullDistance, InSettings.DecorationSwayDistance), InSettings.DecorationRadius);
}

UPCGComponent* AWorldFillActor::MakeComponent(FName InName, UPCGGraph* InGraph, float InRadius)
{
	using namespace WorldFillActorPrivate;

	auto* Component = NewObject<UPCGComponent>(this, InName, RF_Transient);
	Component->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateAtRuntime;
	Component->bIsComponentPartitioned = true;

	// A component made at runtime has no scheduling policy until one is set (the editor makes it when the
	// trigger is changed by hand); the runtime scheduler needs one to rank cells.
	Component->SetSchedulingPolicyClass(UPCGSchedulingPolicyDistanceAndDirection::StaticClass());

	// The cells' generation radius; the unbounded one covers the partitioned component itself.
	Component->bOverrideGenerationRadii = true;
	UScriptStruct* RadiiStruct = FPCGRuntimeGenerationRadii::StaticStruct();
	FPerQualityLevelFloat Radius;
	Radius.Default = InRadius;
	SetProperty(RadiiStruct, &Component->GenerationRadii, TEXT("Radius3200"), Radius);
	SetProperty(RadiiStruct, &Component->GenerationRadii, TEXT("RadiusUnbounded"), Radius);
	Component->GenerationRadii.ComputeHash();

	Component->SetGraphLocal(InGraph);
	AddInstanceComponent(Component);
	Component->RegisterComponent();
	return Component;
}

UPCGGraph* AWorldFillActor::BuildResourcesGraph(UObject& InOuter, float InCullDistance, float InSwayDistance)
{
	using namespace WorldFillActorPrivate;

	UPCGGraph* Graph = NewGraph(InOuter, TEXT("PCG_WorldFill_Resources"));
	UPCGSettings* Settings = nullptr;
	UPCGNode* Points = Graph->AddNodeOfType(UPCGResourcePointsSettings::StaticClass(), Settings);

	// Blocking resources stop the character; neither changes the navigation mesh yet (see D33).
	UPCGNode* Blocking = AddSpawner(*Graph, UCollisionProfile::BlockAll_ProfileName, InCullDistance, InSwayDistance, WorldFillAttributes::Material);
	UPCGNode* Passable = AddSpawner(*Graph, UCollisionProfile::NoCollision_ProfileName, InCullDistance, InSwayDistance, WorldFillAttributes::Material);
	Graph->AddEdge(Points, UPCGResourcePointsSettings::BlockingLabel, Blocking, PCGPinConstants::DefaultInputLabel);
	Graph->AddEdge(Points, UPCGResourcePointsSettings::PassableLabel, Passable, PCGPinConstants::DefaultInputLabel);
	return Graph;
}

UPCGGraph* AWorldFillActor::BuildDecorationGraph(UObject& InOuter, float InCullDistance, float InSwayDistance)
{
	using namespace WorldFillActorPrivate;

	UPCGGraph* Graph = NewGraph(InOuter, TEXT("PCG_WorldFill_Decoration"));
	UPCGSettings* Settings = nullptr;
	UPCGNode* Tiles = Graph->AddNodeOfType(UPCGTilePointsSettings::StaticClass(), Settings);
	UPCGNode* Decoration = Graph->AddNodeOfType(UPCGDecorationPointsSettings::StaticClass(), Settings);
	UPCGNode* Spawner = AddSpawner(*Graph, UCollisionProfile::NoCollision_ProfileName, InCullDistance, InSwayDistance, NAME_None);
	Graph->AddEdge(Tiles, PCGPinConstants::DefaultOutputLabel, Decoration, PCGPinConstants::DefaultInputLabel);
	Graph->AddEdge(Decoration, PCGPinConstants::DefaultOutputLabel, Spawner, PCGPinConstants::DefaultInputLabel);
	return Graph;
}

void AWorldFillActor::FitToMap(const FTileGridLayout& InLayout)
{
	TileOrigin = InLayout.Origin;
	TileSize = InLayout.TileSize;

	// Every level a tile can have, so nothing standing on the map is outside the area.
	const FBox Box = InLayout.GetWorldBounds(MAX_uint8).ExpandBy(FVector(0.0, 0.0, InLayout.LevelHeight));
	SetActorLocation(Box.GetCenter());
	Area->SetBoxExtent(Box.GetExtent(), /*bUpdateOverlaps=*/false);

	// The partition depends on the area, so the cells are laid out again, not only regenerated.
	if (UPCGSubsystem* PCG = UPCGSubsystem::GetInstance(GetWorld()))
	{
		for (UPCGComponent* Component : { ResourcesComponent.Get(), DecorationComponent.Get() })
		{
			if (Component) PCG->RefreshRuntimeGenExecutionSource(Component, EPCGChangeType::GenerationGrid);
		}
	}
}

void AWorldFillActor::RefreshAll()
{
	if (UPCGSubsystem* PCG = UPCGSubsystem::GetInstance(GetWorld()))
	{
		for (UPCGComponent* Component : { ResourcesComponent.Get(), DecorationComponent.Get() })
		{
			if (Component) PCG->RefreshRuntimeGenExecutionSource(Component);
		}
	}
}

void AWorldFillActor::RefreshTiles(EWorldFillLayer InLayer, TConstArrayView<FIntPoint> InTiles)
{
	UPCGComponent* Original = GetComponent(InLayer);
	UPCGSubsystem* PCG = UPCGSubsystem::GetInstance(GetWorld());
	if (!Original || !PCG || InTiles.IsEmpty()) return;

	// One probe per cell: tiles are grouped by the cell their centre falls in.
	TSet<FIntPoint> Cells;
	TArray<FIntPoint> CellTiles;
	for (const FIntPoint& Tile : InTiles)
	{
		const FVector Center(TileOrigin.X + (Tile.X + 0.5) * TileSize, TileOrigin.Y + (Tile.Y + 0.5) * TileSize, 0.0);
		const FIntPoint Cell(FMath::FloorToInt32(Center.X / CellSize), FMath::FloorToInt32(Center.Y / CellSize));
		bool bKnown = false;
		Cells.Add(Cell, &bKnown);
		if (!bKnown) CellTiles.Add(Tile);
	}

	// Cells that are not generated now have nothing to refresh: they read the new data when they come into range.
	TSet<UPCGComponent*> Locals;
	for (const FIntPoint& Tile : CellTiles)
	{
		PCG->ForAllRegisteredIntersectingLocalComponents(Original, WorldFillActorPrivate::TileProbe(TileOrigin, TileSize, Tile),
			[&Locals](UPCGComponent* Local) { Locals.Add(Local); });
	}
	for (UPCGComponent* Local : Locals)
	{
		PCG->RefreshRuntimeGenExecutionSource(Local);
	}
	UE_LOG(LogWorldFill, Verbose, TEXT("%d tiles changed: %d %s cells regenerated"), InTiles.Num(), Locals.Num(),
		InLayer == EWorldFillLayer::Resources ? TEXT("resource") : TEXT("decoration"));
}

UPCGComponent* AWorldFillActor::GetComponent(EWorldFillLayer InLayer) const
{
	return InLayer == EWorldFillLayer::Resources ? ResourcesComponent.Get() : DecorationComponent.Get();
}
