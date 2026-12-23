#include "CropSubsystem.h"

#include "CropBook.h"
#include "CropGrowthPoints.h"
#include "CropShade.h"
#include "CropType.h"
#include "CropVisuals.h"
#include "FarmCalendar.h"
#include "FertilizerBoost.h"
#include "SelfSeeding.h"
#include "SoilWater.h"
#include "StormDamage.h"
#include "StormShelter.h"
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
	Rotation.Reset();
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
	CropRotation::Plant(Rotation.FindOrAdd(InTile), InType.GetCropId());

	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

bool UCropSubsystem::CanHarvest(const FIntPoint& InTile) const
{
	const auto* Crop = Crops.Find(InTile);
	return Crop && Crop->Type && CropGrowth::IsRipe(Crop->State, *Crop->Type);
}

FCropHarvest UCropSubsystem::GetHarvest(const FIntPoint& InTile) const
{
	const auto* Crop = Crops.Find(InTile);
	return Crop && Crop->Type ? CropGrowth::GetHarvest(Crop->State, *Crop->Type) : FCropHarvest();
}

int32 UCropSubsystem::Harvest(const FIntPoint& InTile)
{
	if (!CanHarvest(InTile)) return 0;

	auto& Crop = Crops[InTile];
	const auto& Type = *Crop.Type;
	const int32 Yield = CropGrowth::GetHarvest(Crop.State, Type).Count;

	if (!CropGrowth::Regrow(Crop.State, Type)) Crops.Remove(InTile);

	OnCropHarvested.Broadcast(InTile, Type, Yield);
	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Yield;
}

bool UCropSubsystem::DigUp(const FIntPoint& InTile)
{
	if (!HasCrop(InTile) || CanHarvest(InTile)) return false;

	Crops.Remove(InTile);
	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

float UCropSubsystem::GetGrowthSpeed(const FIntPoint& InTile) const
{
	const auto* Crop = Crops.Find(InTile);
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Crop || !Crop->Type || !Tile) return 1.f;

	TSet<FIntPoint> Tall;
	TArray<FName> Neighbours;
	for (int32 Y = -1; Y <= 1; ++Y)
	{
		for (int32 X = -1; X <= 1; ++X)
		{
			const auto Beside = InTile + FIntPoint(X, Y);
			const auto* Other = Beside == InTile ? nullptr : Crops.Find(Beside);
			if (!Other || !Other->Type) continue;
			Neighbours.Add(Other->Type->GetCropId());
			if (Other->Type->bTall && Other->State.Stage > 0) Tall.Add(Beside);
		}
	}

	const auto* Memory = Rotation.Find(InTile);
	const auto Rate = CropGrowth::BaseRate
		* (Memory ? CropRotation::GetGrowthMultiplier(*Memory) : 1.f)
		* Companions::GetGrowthMultiplier(Crop->Type->GetCropId(), Neighbours, UCropBook::Get().Companions)
		* FertilizerBoost::GrowthPercent(Crop->State.Fertilizer) / 100.f;
	return CropGrowthPoints::GetNightlyGrowth(Rate, 1.f, Tile->Fertility, CropShade::GetSunlight(InTile, Tall, Crop->Type->bTall));
}

bool UCropSubsystem::CanFertilize(const FIntPoint& InTile) const
{
	const auto* Crop = Crops.Find(InTile);
	return Crop && Crop->Type && !CropGrowth::IsRipe(Crop->State, *Crop->Type) && Crop->State.Fertilizer < FertilizerBoost::NumGrades - 1;
}

bool UCropSubsystem::Fertilize(const FIntPoint& InTile)
{
	if (!CanFertilize(InTile)) return false;
	++Crops[InTile].State.Fertilizer;
	return true;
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
		if (Tile && SoilWater::GetWaterFactor(Tile->Water, Type->WaterRange) > 0.f) Growing.Add(Pair.Key);
	}
	return Growing;
}

int32 UCropSubsystem::GrowOvernight(int32 InDay, const TSet<FIntPoint>& InSkipped, TMap<FIntPoint, const UCropType*>* OutFallen)
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	// The season of the day the night ends: an out-of-season crop only waits, it keeps its state.
	const auto Season = FarmCalendar::GetSeason(InDay);

	// All the speeds first: a crop that comes up tonight shades its neighbours from tomorrow on.
	TMap<FIntPoint, float> Speeds;
	Speeds.Reserve(Crops.Num());
	for (const auto& Pair : Crops) Speeds.Add(Pair.Key, GetGrowthSpeed(Pair.Key));

	int32 Grown = 0;
	TArray<FIntPoint> Changed;
	TArray<FIntPoint> Fallen;
	for (auto& Pair : Crops)
	{
		const auto* Type = Pair.Value.Type.Get();
		if (!Type) continue;

		auto& State = Pair.Value.State;
		if (CropGrowth::IsRipe(State, *Type))
		{
			const auto Before = CropGrowth::GetRipeness(State, *Type);
			const auto After = CropGrowth::WaitOvernight(State, *Type);
			if (After == Before) continue;
			Changed.Add(Pair.Key);
			if (After == ECropRipeness::Fallen && !CropGrowth::Regrow(State, *Type)) Fallen.Add(Pair.Key);
			continue;
		}
		if (!Type->GrowsIn(Season) || InSkipped.Contains(Pair.Key)) continue;

		const auto* Tile = Tiles->GetGrid().FindTile(Pair.Key);
		if (!Tile) continue;

		const auto WaterFactor = SoilWater::GetWaterFactor(Tile->Water, Type->WaterRange);
		CropGrowth::ApplyWater(State, WaterFactor);
		if (!CropGrowth::GrowOvernight(State, *Type, WaterFactor * Speeds[Pair.Key])) continue;
		++Grown;
		Changed.Add(Pair.Key);
	}
	for (const auto& Tile : Fallen)
	{
		if (OutFallen) OutFallen->Add(Tile, Crops[Tile].Type.Get());
		Crops.Remove(Tile);
	}

	if (!Changed.IsEmpty()) OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Grown;
}

int32 UCropSubsystem::SowFallen(int32 InSeed, int32 InDay, const TMap<FIntPoint, const UCropType*>& InFallen, const TSet<FIntPoint>& InWeedy)
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	const auto CanTake = [this, Tiles, &InWeedy](const FIntPoint& InTile)
	{
		const auto* Tile = Tiles->GetGrid().FindTile(InTile);
		return Tile && Tile->Type == ETileType::Farmland && !Tile->HasFlag(ETileFlags::Occupied) && !HasCrop(InTile) && !InWeedy.Contains(InTile);
	};
	int32 Sown = 0;
	for (const auto& Pair : SelfSeeding::GetSown(InSeed, InDay, InFallen, CanTake)) if (Plant(Pair.Key, *Pair.Value)) ++Sown;
	return Sown;
}

int32 UCropSubsystem::HitByStorm(int32 InSeed, int32 InDay, TConstArrayView<FIntPoint> InShelters)
{
	TArray<StormShelter::FShelter> Shelters;
	for (const auto& Tile : InShelters) Shelters.AddDefaulted_GetRef().Tile = Tile;

	int32 Hits = 0;
	for (auto& Pair : Crops)
	{
		const int32 Chance = StormDamage::GetChancePercent(EWeatherType::Storm, StormShelter::IsProtected(Pair.Key, Shelters));
		if (!StormDamage::IsHit(InSeed, InDay, Pair.Key, Chance)) continue;
		CropGrowth::Hurt(Pair.Value.State, CropGrowth::StormDamage);
		++Hits;
	}
	return Hits;
}

int32 UCropSubsystem::CountRipe(ECropRipeness InRipeness) const
{
	int32 Count = 0;
	for (const auto& Pair : Crops)
	{
		const UCropType* Type = Pair.Value.Type;
		if (Type && CropGrowth::IsRipe(Pair.Value.State, *Type) && CropGrowth::GetRipeness(Pair.Value.State, *Type) == InRipeness) ++Count;
	}
	return Count;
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
	Crop.State = InState;
	Crop.State.Stage = static_cast<uint8>(FMath::Clamp<int32>(InState.Stage, 0, InType.GetLastStage()));
	if (Crop.State.Stage != InState.Stage) Crop.State.DaysInStage = 0;
	Crop.State.Progress = FMath::Min<uint8>(InState.Progress, 99);
	Crop.State.Health = static_cast<uint8>(FMath::Clamp<int32>(InState.Health, CropGrowth::MinHealth, CropGrowthPoints::FullHealth));
	Crop.State.Stress = static_cast<uint8>(FMath::Min<int32>(InState.Stress, CropGrowthPoints::MaxStress));
	Crop.State.Fertilizer = static_cast<uint8>(FMath::Min<int32>(InState.Fertilizer, FertilizerBoost::NumGrades - 1));

	const FIntPoint Changed[] = { InTile };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return true;
}

void UCropSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	// Only farmland holds crops: a tile turned back into something else (an editor tool, a building)
	// takes its crop with it.
	if (InChange.After.Type == ETileType::Farmland) return;
	Rotation.Remove(InChange.Coordinates);
	if (!Crops.Contains(InChange.Coordinates)) return;

	Crops.Remove(InChange.Coordinates);
	const FIntPoint Changed[] = { InChange.Coordinates };
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}

void UCropSubsystem::HandleWorldReset()
{
	RemoveAll();
}

void UCropSubsystem::RestoreRotation(const FIntPoint& InTile, const CropRotation::FRotationMemory& InMemory)
{
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Tile || Tile->Type != ETileType::Farmland || InMemory.LastCrop.IsNone()) return;

	auto& Memory = Rotation.Add(InTile, InMemory);
	Memory.Repeats = FMath::Clamp(Memory.Repeats, 0, CropRotation::MaxRepeats);
}

void UCropSubsystem::RemoveAll()
{
	Rotation.Reset();
	if (Crops.IsEmpty()) return;

	TArray<FIntPoint> Changed;
	Crops.GetKeys(Changed);
	Crops.Reset();
	OnCropsChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}
