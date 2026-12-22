#include "CropSubsystem.h"

#include "CropType.h"
#include "CropVisuals.h"
#include "FarmCalendar.h"
#include "SoilWater.h"
#include "Temperature.h"
#include "TileWorldSubsystem.h"
#include "Engine/World.h"


void UCropSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>()) BindToTileWorld(*Tiles);
}

void UCropSubsystem::Deinitialize()
{
	UnbindFromTileWorld();
	Crops.Reset();
	Super::Deinitialize();
}

void UCropSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Crops only exist while playing, so their visuals are spawned here rather than placed in the level.
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Visuals = InWorld.SpawnActor<ACropVisuals>(Params);
	if (Visuals) Visuals->Bind(*this);
}

void UCropSubsystem::BindToTileWorld(UTileWorldSubsystem& InTileWorld)
{
	if (TileWorld.Get() == &InTileWorld) return;
	UnbindFromTileWorld();

	TileWorld = &InTileWorld;
	InTileWorld.OnTileChanged.AddUObject(this, &UCropSubsystem::HandleTileChanged);
	InTileWorld.OnWorldCleared.AddUObject(this, &UCropSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UCropSubsystem::HandleWorldReset);
}

void UCropSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	TileWorld.Reset();
}

bool UCropSubsystem::CanPlant(const FIntPoint& InTile, const UCropType* InType) const
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles || !CropGrowth::IsPlantable(InType) || Crops.Contains(InTile)) return false;

	const auto* Tile = Tiles->GetGrid().FindTile(InTile);
	return Tile && Tile->Type == ETileType::Farmland;
}

bool UCropSubsystem::Plant(const FIntPoint& InTile, const UCropType& InType)
{
	if (!CanPlant(InTile, &InType)) return false;

	auto& Crop = Crops.Add(InTile);
	Crop.Type = &InType;

	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

bool UCropSubsystem::CanHarvest(const FIntPoint& InTile) const
{
	const auto* Crop = Crops.Find(InTile);
	return Crop && Crop->Type && CropGrowth::IsRipe(Crop->State, *Crop->Type);
}

int32 UCropSubsystem::Harvest(const FIntPoint& InTile)
{
	if (!CanHarvest(InTile)) return 0;

	auto& Crop = Crops[InTile];
	const auto& Type = *Crop.Type;
	const int32 Yield = FMath::Max(1, Type.HarvestYield);

	if (!CropGrowth::Regrow(Crop.State, Type)) Crops.Remove(InTile);

	OnCropHarvested.Broadcast(InTile, Type, Yield);
	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Yield;
}

TArray<FIntPoint> UCropSubsystem::GetGrowingTonight(int32 InDay) const
{
	TArray<FIntPoint> Growing;
	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return Growing;

	const auto Season = FarmCalendar::GetSeason(InDay);
	for (const auto& Pair : Crops)
	{
		const UCropType* Type = Pair.Value.Type;
		if (!Type || !Type->GrowsIn(Season) || CropGrowth::IsRipe(Pair.Value.State, *Type)) continue;
		const auto* Tile = Tiles->GetGrid().FindTile(Pair.Key);
		if (Tile && SoilWater::GetWaterFactor(Tile->Water, Type->WaterRange) >= 1.f) Growing.Add(Pair.Key);
	}
	return Growing;
}

int32 UCropSubsystem::GrowOvernight(int32 InDay, const TSet<FIntPoint>& InSkipped)
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	// The season of the day the night ends: an out-of-season crop only waits, it keeps its state.
	const auto Season = FarmCalendar::GetSeason(InDay);

	TArray<FIntPoint> Changed;
	for (auto& Pair : Crops)
	{
		const auto* Type = Pair.Value.Type.Get();
		if (!Type || !Type->GrowsIn(Season) || InSkipped.Contains(Pair.Key)) continue;

		const auto* Tile = Tiles->GetGrid().FindTile(Pair.Key);
		if (!Tile) continue;

		const auto WaterFactor = SoilWater::GetWaterFactor(Tile->Water, Type->WaterRange);
		if (CropGrowth::GrowOvernight(Pair.Value.State, *Type, WaterFactor)) Changed.Add(Pair.Key);
	}

	if (!Changed.IsEmpty()) OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Changed.Num();
}

TArray<FIntPoint> UCropSubsystem::GetKilledBy(int32 InNightTemperature) const
{
	TArray<FIntPoint> Killed;
	for (const auto& Pair : Crops)
	{
		const UCropType* Type = Pair.Value.Type;
		if (Type && Temperature::IsKilledByFrost(InNightTemperature, Type->GrowsIn(EFarmSeason::Winter))) Killed.Add(Pair.Key);
	}
	return Killed;
}

int32 UCropSubsystem::Freeze(int32 InNightTemperature)
{
	const auto Killed = GetKilledBy(InNightTemperature);
	if (Killed.IsEmpty()) return 0;

	for (const auto& Tile : Killed) Crops.Remove(Tile);
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Killed));
	return Killed.Num();
}

bool UCropSubsystem::RestoreCrop(const FIntPoint& InTile, const UCropType& InType, const FCropState& InState)
{
	if (!CanPlant(InTile, &InType)) return false;

	auto& Crop = Crops.Add(InTile);
	Crop.Type = &InType;
	Crop.State.Stage = static_cast<uint8>(FMath::Clamp<int32>(InState.Stage, 0, InType.GetLastStage()));
	Crop.State.DaysInStage = Crop.State.Stage == InState.Stage ? InState.DaysInStage : 0;

	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

void UCropSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	// Only farmland holds crops: a tile turned back into something else (an editor tool, a building)
	// takes its crop with it.
	if (InChange.After.Type == ETileType::Farmland || !Crops.Contains(InChange.Coordinates)) return;

	Crops.Remove(InChange.Coordinates);
	const FIntPoint Changed[] = { InChange.Coordinates };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}

void UCropSubsystem::HandleWorldReset()
{
	RemoveAll();
}

void UCropSubsystem::RemoveAll()
{
	if (Crops.IsEmpty()) return;

	TArray<FIntPoint> Changed;
	Crops.GetKeys(Changed);
	Crops.Reset();
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}
