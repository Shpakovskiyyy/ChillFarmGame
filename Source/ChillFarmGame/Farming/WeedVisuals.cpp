#include "WeedVisuals.h"

#include "FarmlandRevert.h"
#include "TileWorldSubsystem.h"
#include "WorldFillSettings.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGWeedVisuals, Log, All);


namespace WeedVisualsPrivate
{
	// Made by AssetTools/tools/blender_weeds.py. Every kind has a second model without flowers, <Name>Leafy.
	const TCHAR* const Kinds[] = { TEXT("Dandelion"), TEXT("Plantain"), TEXT("Grass"), TEXT("Thistle"), TEXT("Dock") };
	constexpr int32 KindCount = UE_ARRAY_COUNT(Kinds);

	// The models are made for tiles of a metre.
	constexpr double ModelTileSize = 100.0;

	// As much as the crops they grow among.
	constexpr float WindResponse = 0.6f;

	// How plants stand on one kind of ground. Distances are in tiles.
	struct FWeedLook
	{
		int32 FirstKind = 0;
		int32 LastKind = 0;
		int32 Plants = 0;
		int32 Clumps = 0;
		// How far from its clump's middle a plant stands, at most.
		double ClumpRadius = 0.0;
		double Size = 1.0;
	};
	constexpr FWeedLook Sprouts = { 0, 1, 4, 2, 0.16, 0.85 };
	constexpr FWeedLook Tangle = { 2, 4, 12, 4, 0.27, 1.0 };

	// Clumps and single plants keep this far from the tile's middle, at most.
	constexpr double ClumpReach = 0.40;
	constexpr double PlantReach = 0.46;

	// Most of a tile is one kind, with some of the others in between.
	constexpr float MainKindShare = 0.6f;

	// Each clump has one big plant, often in flower. The ones around it are smaller and mostly leaves.
	constexpr double BigSize = 1.05;
	constexpr double SmallestSize = 0.5;
	constexpr double LargestSmallSize = 0.9;
	constexpr float BigFlowerShare = 0.6f;
	constexpr float SmallFlowerShare = 0.2f;

	int32 GetModelIndex(int32 InKind, bool bInFlower)
	{
		return InKind * 2 + (bInFlower ? 0 : 1);
	}

	void AddPlants(const FIntPoint& InTile, const FVector& InGround, double InTileSize, const FWeedLook& InLook,
		TArray<TArray<FTransform>>& OutModels)
	{
		// The same tile always looks the same, so a redraw does not move the plants.
		const FRandomStream Random(static_cast<int32>(GetTypeHash(InTile)));
		const int32 MainKind = Random.RandRange(InLook.FirstKind, InLook.LastKind);

		TArray<FVector2D, TInlineAllocator<4>> Clumps;
		for (int32 Clump = 0; Clump < InLook.Clumps; ++Clump)
		{
			const double X = Random.FRandRange(-ClumpReach, ClumpReach);
			const double Y = Random.FRandRange(-ClumpReach, ClumpReach);
			Clumps.Emplace(X, Y);
		}

		for (int32 Plant = 0; Plant < InLook.Plants; ++Plant)
		{
			const bool bBig = Plant < InLook.Clumps;
			const double Distance = Random.FRandRange(0.0, InLook.ClumpRadius);
			const double Direction = Random.FRandRange(0.0, UE_DOUBLE_TWO_PI);
			auto Place = Clumps[Plant % InLook.Clumps] + Distance * FVector2D(FMath::Cos(Direction), FMath::Sin(Direction));
			Place = Place.ClampAxes(-PlantReach, PlantReach);

			const bool bMain = Random.FRand() < MainKindShare;
			const int32 Kind = bMain ? MainKind : Random.RandRange(InLook.FirstKind, InLook.LastKind);
			const bool bInFlower = Random.FRand() < (bBig ? BigFlowerShare : SmallFlowerShare);
			const double Size = InLook.Size * (bBig ? BigSize : Random.FRandRange(SmallestSize, LargestSmallSize));
			const FRotator Turn(0.0, Random.FRandRange(0.0, 360.0), 0.0);

			OutModels[GetModelIndex(Kind, bInFlower)].Emplace(Turn, InGround + FVector(Place * InTileSize, 0.0),
				FVector(Size * InTileSize / ModelTileSize));
		}
	}
}


AWeedVisuals::AWeedVisuals()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AWeedVisuals::Bind(UFarmlandRevertSubsystem& InWeeds)
{
	Weeds = &InWeeds;
	InWeeds.OnWeedsChanged.AddUObject(this, &AWeedVisuals::Redraw);
	Redraw();
}

void AWeedVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Subsystem = Weeds.Get()) Subsystem->OnWeedsChanged.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void AWeedVisuals::CreateModels()
{
	using namespace WeedVisualsPrivate;

	for (int32 Index = 0; Index < KindCount * 2; ++Index)
	{
		const auto Name = FString::Printf(TEXT("SM_Weed_%s%s"), Kinds[Index / 2], Index % 2 ? TEXT("Leafy") : TEXT(""));
		const auto Path = FString::Printf(TEXT("/Game/ChillFarmGame/Weeds/%s.%s"), *Name, *Name);
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!Mesh)
		{
			UE_LOG(LogCFGWeedVisuals, Warning, TEXT("No weed model %s"), *Path);
			Models.Add(nullptr);
			continue;
		}

		auto* Model = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		Model->SetStaticMesh(Mesh);
		// Custom data 0: how much the wind moves the plant, read by M_ToonProp.
		Model->NumCustomDataFloats = 1;
		Model->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt32(GetDefault<UWorldFillSettings>()->ResourceSwayDistance));
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Model->SetCanEverAffectNavigation(false);
		Model->SetupAttachment(RootComponent);
		Model->RegisterComponent();
		AddInstanceComponent(Model);
		Models.Add(Model);
	}
}

void AWeedVisuals::Redraw()
{
	using namespace WeedVisualsPrivate;

	TArray<TArray<FTransform>> Plants;
	Plants.SetNum(KindCount * 2);

	const auto* Subsystem = Weeds.Get();
	const auto* Tiles = Subsystem ? Subsystem->GetTileWorld() : nullptr;
	if (Tiles)
	{
		const auto& Layout = Tiles->GetLayout();
		for (const auto& Point : Subsystem->GetWeedyTiles())
		{
			const auto& Tile = Tiles->GetGrid().GetTile(Point);
			const auto Ground = Layout.TileCenter(Point, TileData::GetTopLevel(Tile));
			AddPlants(Point, Ground, Layout.TileSize, Tile.Type == ETileType::Dirt ? Tangle : Sprouts, Plants);
		}
	}

	// A tended farm never loads them.
	const bool bAnyPlants = Plants.ContainsByPredicate([](const auto& InPlants) { return !InPlants.IsEmpty(); });
	if (Models.IsEmpty() && bAnyPlants) CreateModels();

	for (int32 Index = 0; Index < Models.Num(); ++Index)
	{
		auto* Model = Models[Index].Get();
		if (!Model) continue;

		Model->ClearInstances();
		if (Plants[Index].IsEmpty()) continue;
		for (const int32 Added : Model->AddInstances(Plants[Index], true, true))
		{
			Model->SetCustomDataValue(Added, 0, WindResponse, false);
		}
		Model->MarkRenderStateDirty();
	}
}
