#include "WeedVisuals.h"

#include "FarmlandRevert.h"
#include "PlaceableShapes.h"
#include "TileWorldSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace WeedVisualsPrivate
{
	const FLinearColor LeafColor(0.16f, 0.3f, 0.07f);

	// Engine shapes are 100 units with the pivot in the middle.
	constexpr double ShapeSize = 100.0;
	constexpr double LeafWidth = 0.05;
	constexpr int32 LeavesPerPlant = 5;

	// How far a plant stands from the tile's middle, at most.
	constexpr double Spread = 40.0;

	// How plants look on one kind of ground. Heights are in hundreds of units.
	struct FWeedLook
	{
		int32 Plants = 0;
		double MinHeight = 0.0;
		double MaxHeight = 0.0;
		// Degrees a leaf leans out from upright.
		double Lean = 0.0;
	};
	constexpr FWeedLook Rosettes = { 4, 0.12, 0.2, 50.0 };
	constexpr FWeedLook Tangle = { 9, 0.2, 0.38, 25.0 };

	void AddPlants(const FIntPoint& InTile, const FVector& InGround, const FWeedLook& InLook, TArray<FTransform>& OutLeaves)
	{
		// The same tile always looks the same, so a redraw does not move the plants.
		const FRandomStream Random(static_cast<int32>(GetTypeHash(InTile)));
		for (int32 Plant = 0; Plant < InLook.Plants; ++Plant)
		{
			const auto Root = InGround + FVector(Random.FRandRange(-Spread, Spread), Random.FRandRange(-Spread, Spread), 0.0);
			const double Height = Random.FRandRange(InLook.MinHeight, InLook.MaxHeight);
			const double Turn = Random.FRandRange(0.0, 360.0);
			for (int32 Leaf = 0; Leaf < LeavesPerPlant; ++Leaf)
			{
				const FRotator Rotation(-InLook.Lean, Turn + 360.0 * Leaf / LeavesPerPlant, 0.0);
				const auto Middle = Root + Rotation.RotateVector(FVector::UpVector) * (0.5 * Height * ShapeSize);
				OutLeaves.Emplace(Rotation, Middle, FVector(LeafWidth, LeafWidth, Height));
			}
		}
	}
}


AWeedVisuals::AWeedVisuals()
{
	PrimaryActorTick.bCanEverTick = false;
	Leaves = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Leaves"));
	Leaves->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Leaves->SetCanEverAffectNavigation(false);
	RootComponent = Leaves;
}

void AWeedVisuals::Bind(UFarmlandRevertSubsystem& InWeeds)
{
	Weeds = &InWeeds;
	Leaves->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")));
	if (auto* Base = LoadObject<UMaterialInterface>(nullptr, PlaceableShapes::MaterialPath))
	{
		auto* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), WeedVisualsPrivate::LeafColor);
		Leaves->SetMaterial(0, Material);
	}
	InWeeds.OnWeedsChanged.AddUObject(this, &AWeedVisuals::Redraw);
	Redraw();
}

void AWeedVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Subsystem = Weeds.Get()) Subsystem->OnWeedsChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void AWeedVisuals::Redraw()
{
	using namespace WeedVisualsPrivate;

	const auto* Subsystem = Weeds.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	TArray<FTransform> Transforms;
	if (Tiles)
	{
		for (const auto& Point : Subsystem->GetWeedyTiles())
		{
			const auto& Tile = Tiles->GetGrid().GetTile(Point);
			const auto Ground = Tiles->GetLayout().TileCenter(Point, TileData::GetTopLevel(Tile));
			AddPlants(Point, Ground, Tile.Type == ETileType::Dirt ? Tangle : Rosettes, Transforms);
		}
	}
	Leaves->ClearInstances();
	if (!Transforms.IsEmpty()) Leaves->AddInstances(Transforms, false, true);
}
