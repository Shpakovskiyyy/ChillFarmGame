#include "CropVisuals.h"

#include "CropSubsystem.h"
#include "CropType.h"
#include "PlaceableShapes.h"
#include "TileWorldSubsystem.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"


ACropVisuals::ACropVisuals()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void ACropVisuals::Bind(UCropSubsystem& InCrops)
{
	if (auto* Old = Crops.Get()) Old->OnCropsChanged.RemoveAll(this);

	Crops = &InCrops;
	InCrops.OnCropsChanged.AddUObject(this, &ACropVisuals::HandleCropsChanged);
	RebuildAll();
}

void ACropVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Old = Crops.Get()) Old->OnCropsChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void ACropVisuals::HandleCropsChanged(TConstArrayView<FIntPoint> InTiles)
{
	RebuildAll();
}

UMaterialInterface* ACropVisuals::GetMaterial(const FCropStage& InStage)
{
	if (!InStage.Material.IsNull() || InStage.Color.A == 0) return InStage.Material.LoadSynchronous();

	auto& Tint = Tints.FindOrAdd(InStage.Color.DWColor());
	if (!Tint)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath);
		Tint = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
		if (Tint) Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(InStage.Color));
	}
	return Tint;
}

UHierarchicalInstancedStaticMeshComponent* ACropVisuals::GetComponent(UStaticMesh* InMesh, UMaterialInterface* InMaterial)
{
	const auto Key = InMesh->GetPathName() + TEXT("|") + GetPathNameSafe(InMaterial);
	if (auto* Found = Components.Find(Key)) return *Found;

	auto* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Component->SetStaticMesh(InMesh);
	if (InMaterial) Component->SetMaterial(0, InMaterial);
	// Custom data 0: how much the wind moves the crop (UCropType::WindResponse), read by M_ToonProp.
	Component->NumCustomDataFloats = 1;

	// Crops are small and the player walks through them: they neither block nor affect navigation.
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	AddInstanceComponent(Component);

	Components.Add(Key, Component);
	return Component;
}

void ACropVisuals::RebuildAll()
{
	for (const auto& Pair : Components) if (Pair.Value) Pair.Value->ClearInstances();

	const auto* CropWorld = Crops.Get();
	const auto* TileWorld = CropWorld ? CropWorld->GetTileWorld() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles()) return;

	struct FCropInstances
	{
		TArray<FTransform> Transforms;
		TArray<float> Wind;
	};

	const auto& Layout = TileWorld->GetLayout();
	TMap<UHierarchicalInstancedStaticMeshComponent*, FCropInstances> Instances;

	for (const auto& Pair : CropWorld->GetCrops())
	{
		const UCropType* Type = Pair.Value.Type;
		if (!Type || !Type->Stages.IsValidIndex(Pair.Value.State.Stage)) continue;

		const auto& Stage = Type->Stages[Pair.Value.State.Stage];
		const auto* Tile = TileWorld->GetGrid().FindTile(Pair.Key);
		// Loads the stage's art the first time it is drawn, unless something loaded it ahead
		// (AFarmStation does for the seeds it sells).
		auto* Mesh = Stage.Mesh.LoadSynchronous();
		if (!Mesh || !Tile) continue;

		// A rotten crop has collapsed.
		constexpr double RottenHeight = 0.4;
		auto Scale = Stage.Scale;
		if (CropGrowth::GetRipeness(Pair.Value.State, *Type) == ECropRipeness::Rotten) Scale.Z *= RottenHeight;

		// Stand the mesh on the surface, centred on the tile, whatever its pivot.
		const auto Bounds = Mesh->GetBoundingBox();
		const FVector Offset(-Bounds.GetCenter().X * Scale.X, -Bounds.GetCenter().Y * Scale.Y, -Bounds.Min.Z * Scale.Z);
		const auto Location = Layout.TileCenter(Pair.Key, Tile->Height) + Offset;

		auto& Group = Instances.FindOrAdd(GetComponent(Mesh, GetMaterial(Stage)));
		Group.Transforms.Add(FTransform(FQuat::Identity, Location, Scale));
		Group.Wind.Add(Type->WindResponse);
	}

	for (auto& Pair : Instances)
	{
		const auto Added = Pair.Key->AddInstances(Pair.Value.Transforms, true, true);
		for (int32 Index = 0; Index < Added.Num(); ++Index)
		{
			Pair.Key->SetCustomDataValue(Added[Index], 0, Pair.Value.Wind[Index], false);
		}
		Pair.Key->MarkRenderStateDirty();
	}
}
