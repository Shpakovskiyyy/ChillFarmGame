#include "CropVisuals.h"

#include "CropSubsystem.h"
#include "CropType.h"
#include "TileWorldSubsystem.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"


ACropVisuals::ACropVisuals()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void ACropVisuals::Bind(UCropSubsystem& InCrops)
{
	if (UCropSubsystem* Old = Crops.Get()) Old->OnCropsChanged.RemoveAll(this);

	Crops = &InCrops;
	InCrops.OnCropsChanged.AddUObject(this, &ACropVisuals::HandleCropsChanged);
	RebuildAll();
}

void ACropVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UCropSubsystem* Old = Crops.Get()) Old->OnCropsChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void ACropVisuals::HandleCropsChanged(TConstArrayView<FIntPoint> InTiles)
{
	RebuildAll();
}

UHierarchicalInstancedStaticMeshComponent* ACropVisuals::GetComponent(UStaticMesh* InMesh, UMaterialInterface* InMaterial)
{
	const FString Key = InMesh->GetPathName() + TEXT("|") + GetPathNameSafe(InMaterial);
	if (TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* Found = Components.Find(Key)) return *Found;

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
	for (const TPair<FString, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& Pair : Components)
	{
		if (Pair.Value) Pair.Value->ClearInstances();
	}

	const UCropSubsystem* CropWorld = Crops.Get();
	const UTileWorldSubsystem* TileWorld = CropWorld ? CropWorld->GetTileWorld() : nullptr;
	if (!TileWorld || !TileWorld->HasTiles()) return;

	struct FCropInstances
	{
		TArray<FTransform> Transforms;
		TArray<float> Wind;
	};

	const FTileGridLayout& Layout = TileWorld->GetLayout();
	TMap<UHierarchicalInstancedStaticMeshComponent*, FCropInstances> Instances;

	for (const TPair<FIntPoint, FPlantedCrop>& Pair : CropWorld->GetCrops())
	{
		const UCropType* Type = Pair.Value.Type;
		if (!Type || !Type->Stages.IsValidIndex(Pair.Value.State.Stage)) continue;

		const FCropStage& Stage = Type->Stages[Pair.Value.State.Stage];
		const FTileData* Tile = TileWorld->GetGrid().FindTile(Pair.Key);
		// Loads the stage's art the first time it is drawn, unless something loaded it ahead
		// (AFarmStation does for the seeds it sells).
		UStaticMesh* Mesh = Stage.Mesh.LoadSynchronous();
		if (!Mesh || !Tile) continue;

		// Stand the mesh on the surface, centred on the tile, whatever its pivot.
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Offset(-Bounds.GetCenter().X * Stage.Scale.X, -Bounds.GetCenter().Y * Stage.Scale.Y, -Bounds.Min.Z * Stage.Scale.Z);
		const FVector Location = Layout.TileCenter(Pair.Key, Tile->Height) + Offset;

		FCropInstances& Group = Instances.FindOrAdd(GetComponent(Mesh, Stage.Material.LoadSynchronous()));
		Group.Transforms.Add(FTransform(FQuat::Identity, Location, Stage.Scale));
		Group.Wind.Add(Type->WindResponse);
	}

	for (TPair<UHierarchicalInstancedStaticMeshComponent*, FCropInstances>& Pair : Instances)
	{
		const TArray<int32> Added = Pair.Key->AddInstances(Pair.Value.Transforms, true, true);
		for (int32 Index = 0; Index < Added.Num(); ++Index)
		{
			Pair.Key->SetCustomDataValue(Added[Index], 0, Pair.Value.Wind[Index], false);
		}
		Pair.Key->MarkRenderStateDirty();
	}
}
