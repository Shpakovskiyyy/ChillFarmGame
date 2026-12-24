#include "PlaceableSubsystem.h"

#include "Campfire.h"
#include "CraftBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmInventory.h"
#include "FarmSaveGame.h"
#include "FenceShape.h"
#include "PlaceableVisuals.h"
#include "ResourceRules.h"
#include "ResourceSubsystem.h"
#include "SoilWater.h"
#include "Sprinklers.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"
#include "Workshops.h"

#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogPlaceables, Log, All);


namespace PlaceableSubsystemPrivate
{
	constexpr int32 MinutesPerDay = 24 * 60;
	// From the morning until the clock runs out.
	constexpr int32 MinutesAwake = static_cast<int32>((FarmCalendar::DayEndHour - FarmCalendar::DayStartHour) * 60.f);

	const FName SprinklerStep(TEXT("Sprinkler"));
	const FIntPoint Sides[] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };

	bool JoinsFences(const FPlacedThing* InThing)
	{
		return InThing && InThing->Type && (InThing->Type->Kind == EPlaceableKind::Fence || InThing->Type->Kind == EPlaceableKind::Gate);
	}
}


bool UPlaceableSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Things are only placed while playing.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPlaceableSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	auto* CropWorld = Collection.InitializeDependency<UCropSubsystem>();
	auto* ResourceWorld = Collection.InitializeDependency<UResourceSubsystem>();
	if (Tiles) Bind(*Tiles, CropWorld, ResourceWorld);
}

void UPlaceableSubsystem::Deinitialize()
{
	UnbindFromTileWorld();
	Things.Reset();
	Super::Deinitialize();
}

void UPlaceableSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Visuals = InWorld.SpawnActor<APlaceableVisuals>(Params);
	if (Visuals) Visuals->Bind(*this);
}

TStatId UPlaceableSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlaceableSubsystem, STATGROUP_Tickables);
}

void UPlaceableSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem* InCrops, UResourceSubsystem* InResources)
{
	UnbindFromTileWorld();
	TileWorld = &InTileWorld;
	Crops = InCrops;
	Resources = InResources;
	InTileWorld.OnTileChanged.AddUObject(this, &UPlaceableSubsystem::HandleTileChanged);
	InTileWorld.OnWorldCleared.AddUObject(this, &UPlaceableSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UPlaceableSubsystem::HandleWorldReset);
}

void UPlaceableSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	TileWorld.Reset();
}

void UPlaceableSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const auto* World = GetWorld();
	const auto* DayCycle = World && World->HasBegunPlay() ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	if (!DayCycle) return;

	const int32 Minute = FMath::FloorToInt32(DayCycle->GetTimeOfDay01() * PlaceableSubsystemPrivate::MinutesAwake);
	// Below 0 on a new morning: the night has put the fires out.
	const int32 Passed = BurntToMinute.IsSet() ? Minute - BurntToMinute.GetValue() : 0;
	BurntToMinute = Minute;
	if (Passed < 1) return;

	Burn(Passed);
	const auto* Weather = World->GetSubsystem<UWeatherSubsystem>();
	Work(Passed, Weather && Weather->HasSeed() ? Weather->GetToday().Type : EWeatherType::Clear);
}

TArray<FIntPoint> UPlaceableSubsystem::GetTilesOf(EPlaceableKind InKind) const
{
	TArray<FIntPoint> Tiles;
	for (const auto& Pair : Things) if (Pair.Value.Type && Pair.Value.Type->Kind == InKind) Tiles.Add(Pair.Key);
	return Tiles;
}

uint8 UPlaceableSubsystem::GetFenceMask(const FIntPoint& InTile) const
{
	using namespace PlaceableSubsystemPrivate;
	TSet<FIntPoint> Fences;
	for (const auto& Offset : { FIntPoint(0, -1), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0) })
	{
		if (JoinsFences(FindThing(InTile + Offset))) Fences.Add(InTile + Offset);
	}
	return FenceShape::GetMask(InTile, Fences);
}

bool UPlaceableSubsystem::CanPlace(const FIntPoint& InTile, const FIntPoint& InFarmerTile) const
{
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Tile || Things.Contains(InTile)) return false;
	if (Resources.IsValid() && Resources->GetKeepClear().Contains(InTile)) return false;
	return PlaceableRules::CanPlaceOn(*Tile, Crops.IsValid() && Crops->HasCrop(InTile), InTile == InFarmerTile);
}

bool UPlaceableSubsystem::CanPlace(const FIntPoint& InTile, const UPlaceableType& InType, const FIntPoint& InFarmerTile) const
{
	return CanPlace(InTile, InFarmerTile) && HasWhatItNeeds(InTile, InType);
}

bool UPlaceableSubsystem::HasWhatItNeeds(const FIntPoint& InTile, const UPlaceableType& InType) const
{
	if (InType.Kind == EPlaceableKind::SapTap) return CountTrees(InTile) > 0;
	if (InType.Kind != EPlaceableKind::CrabPot) return true;

	const auto* Tiles = TileWorld.Get();
	for (const auto& Offset : PlaceableSubsystemPrivate::Sides)
	{
		const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile + Offset) : nullptr;
		if (Tile && Tile->Type == ETileType::Water) return true;
	}
	return false;
}

bool UPlaceableSubsystem::Place(const FIntPoint& InTile, const UPlaceableType& InType, const FTileChangeContext& InContext,
	const FIntPoint& InFarmerTile)
{
	if (!CanPlace(InTile, InType, InFarmerTile)) return false;

	FPlacedThing Thing;
	Thing.Type = &InType;
	SetThing(InTile, Thing, InContext);
	return true;
}

TOptional<FPlacedThing> UPlaceableSubsystem::Remove(const FIntPoint& InTile, const FTileChangeContext& InContext)
{
	FPlacedThing Thing;
	if (!Things.RemoveAndCopyValue(InTile, Thing)) return {};

	SetOccupied(InTile, false, InContext);
	Notify(InTile);
	return Thing;
}

bool UPlaceableSubsystem::Change(const FIntPoint& InTile, TFunctionRef<void(FPlacedThing&)> InChange)
{
	auto* Thing = Things.Find(InTile);
	if (!Thing) return false;
	InChange(*Thing);
	Notify(InTile);
	return true;
}

void UPlaceableSubsystem::PassNight(int32 InDay, EWeatherType InWeather)
{
	// The rest of the day, however early the farmer went to bed, and the hours until the morning.
	Work(PlaceableSubsystemPrivate::MinutesPerDay - BurntToMinute.Get(PlaceableSubsystemPrivate::MinutesAwake), InWeather);
	BurntToMinute = 0;

	TArray<FIntPoint> Changed;
	for (auto& Pair : Things)
	{
		FPlaceableNight Night;
		Night.Season = FarmCalendar::GetSeason(InDay);
		Night.Weather = InWeather;
		if (Pair.Value.Type && Pair.Value.Type->Kind == EPlaceableKind::Beehive) Night.Flowers = CountFlowers(Pair.Key, Night.Season);
		if (Pair.Value.Type && Pair.Value.Type->Kind == EPlaceableKind::SapTap) Night.Trees = CountTrees(Pair.Key);

		const int32 AmountBefore = Pair.Value.Amount;
		const int32 NightsBefore = Pair.Value.NightsLeft;
		const int32 StageBefore = PlaceableRules::GetTreeStage(Pair.Value);
		PlaceableRules::PassNight(Pair.Value, Night);
		if (Pair.Value.Amount != AmountBefore || Pair.Value.NightsLeft != NightsBefore || PlaceableRules::GetTreeStage(Pair.Value) != StageBefore) Changed.Add(Pair.Key);
	}
	if (!Changed.IsEmpty()) OnPlaceablesChanged.Broadcast(Changed);
}

int32 UPlaceableSubsystem::WaterFields(int32 InComingRain)
{
	auto* Tiles = TileWorld.Get();
	if (!Tiles || !Tiles->HasTiles()) return 0;

	const auto& Grid = Tiles->GetGrid();
	TMap<FIntPoint, FTileMutation> Dry;
	for (const auto& Pair : Things)
	{
		if (!Pair.Value.Type || Pair.Value.Type->Kind != EPlaceableKind::Sprinkler) continue;
		for (const auto& Covered : Sprinklers::GetCovered(Pair.Key, Pair.Value.Type->Tier, Grid.GetSize()))
		{
			const auto& Tile = Grid.GetTile(Covered);
			if (Tile.Type != ETileType::Farmland) continue;

			const auto* Crop = Crops.IsValid() ? Crops->FindCrop(Covered) : nullptr;
			const auto Range = Crop && Crop->Type ? Crop->Type->WaterRange : FSoilWaterRange();
			const int32 Wanted = SoilWater::Add(Range.Min, -InComingRain);
			if (Tile.Water < Wanted) Dry.Add(Covered, FTileMutation().SetWater(static_cast<uint8>(Wanted)));
		}
	}
	if (Dry.IsEmpty()) return 0;

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::Simulation;
	Context.Step = PlaceableSubsystemPrivate::SprinklerStep;
	Context.Instigator = this;
	return Tiles->MutateTiles(Dry.Array(), Context);
}

void UPlaceableSubsystem::Burn(int32 InMinutes)
{
	TArray<FIntPoint> WentOut;
	for (auto& Pair : Things)
	{
		if (!PlaceableRules::IsFireLit(Pair.Value)) continue;
		FCampfire Fire;
		Fire.Fuel = Pair.Value.Amount;
		Fire.Tick(InMinutes);
		Pair.Value.Amount = Fire.Fuel;
		if (!Fire.IsLit()) WentOut.Add(Pair.Key);
	}
	if (!WentOut.IsEmpty()) OnPlaceablesChanged.Broadcast(WentOut);
}

void UPlaceableSubsystem::Work(int32 InMinutes, EWeatherType InWeather)
{
	for (auto& Pair : Things) Workshops::PassMinutes(Pair.Value, InMinutes, WeatherRules::IsWet(InWeather));
}

void UPlaceableSubsystem::CaptureTo(TArray<FSavedPlaceable>& OutSaved) const
{
	OutSaved.Reset();
	for (const auto& Pair : Things)
	{
		if (!Pair.Value.Type) continue;
		auto& Saved = OutSaved.AddDefaulted_GetRef();
		Saved.Coordinates = Pair.Key;
		Saved.Type = FSoftObjectPath(Pair.Value.Type.Get());
		Saved.Amount = Pair.Value.Amount;
		Saved.Crop = FSoftObjectPath(Pair.Value.Crop.Get());
		Saved.NightsLeft = Pair.Value.NightsLeft;
		Saved.Waiting = Pair.Value.Waiting;
		Saved.NightsWorked = Pair.Value.NightsWorked;
		Saved.Item = FSoftObjectPath(Pair.Value.Item.Get());
		Saved.MinutesWorked = Pair.Value.MinutesWorked;
	}
}

void UPlaceableSubsystem::RemoveAll(const FTileChangeContext& InContext)
{
	TArray<FIntPoint> Tiles;
	Things.GetKeys(Tiles);
	Things.Reset();
	for (const auto& Tile : Tiles) SetOccupied(Tile, false, InContext);
	OnPlaceablesReset.Broadcast();
}

int32 UPlaceableSubsystem::Restore(TConstArrayView<FSavedPlaceable> InSaved, bool bInSameMap,
	TFunctionRef<bool(const FIntPoint&)> InIsUnderBuilding, const FTileChangeContext& InContext, FFarmInventory& OutReturned)
{
	// The clock moves with a load, and no fire burnt in between.
	BurntToMinute.Reset();

	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	int32 Returned = 0;
	int32 Missing = 0;
	for (const auto& Saved : InSaved)
	{
		const auto* Tile = Tiles->GetGrid().FindTile(Saved.Coordinates);
		const auto bHasResource = Resources.IsValid() && Resources->HasResource(Saved.Coordinates);
		const auto bUnderBuilding = InIsUnderBuilding(Saved.Coordinates);
		const auto* Type = Cast<UPlaceableType>(FarmSave::ResolveItem(Saved.Type));
		if (!Type)
		{
			// Nothing stands there any more, so nothing may hold the tile either.
			++Missing;
			if (bInSameMap && Tile && !bHasResource && !bUnderBuilding && !Things.Contains(Saved.Coordinates)) SetOccupied(Saved.Coordinates, false, InContext);
			continue;
		}

		FPlacedThing Thing;
		Thing.Type = Type;
		Thing.Amount = FMath::Max(0, Saved.Amount);
		Thing.Crop = FarmSave::ResolveCrop(Saved.Crop);
		Thing.NightsLeft = FMath::Max(0, Saved.NightsLeft);
		Thing.Waiting = FMath::Max(0, Saved.Waiting);
		Thing.NightsWorked = FMath::Max(0, Saved.NightsWorked);
		Thing.Item = FarmSave::ResolveItem(Saved.Item);
		Thing.MinutesWorked = FMath::Max(0, Saved.MinutesWorked);
		if (Workshops::TakesTime(Type->Kind) && !Thing.Item)
		{
			// Empty, or its goods no longer exist.
			Thing.Amount = 0;
			Thing.Waiting = 0;
			Thing.MinutesWorked = 0;
		}

		// On the same map the tile is already as it was saved, Occupied included, so only the ground is asked.
		const auto bFits = bInSameMap
			? Tile && ResourceRules::CanStandOn(*Tile) && !Things.Contains(Saved.Coordinates)
			: CanPutBack(Saved.Coordinates, *Type);
		if (!bFits || bUnderBuilding)
		{
			AddAsItems(Thing, OutReturned);
			++Returned;
			continue;
		}
		if (bHasResource) Resources->RemoveResource(Saved.Coordinates, InContext);
		SetThing(Saved.Coordinates, Thing, InContext);
	}
	if (Missing > 0) UE_LOG(LogPlaceables, Warning, TEXT("%d saved placed things were dropped: their item type no longer exists"), Missing);
	return Returned;
}

bool UPlaceableSubsystem::CanPutBack(const FIntPoint& InTile, const UPlaceableType& InType) const
{
	if (!Resources.IsValid() || !Resources->HasResource(InTile)) return CanPlace(InTile, InType);
	if (Things.Contains(InTile) || Resources->GetKeepClear().Contains(InTile)) return false;

	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	return Tile && ResourceRules::CanStandOn(*Tile) && HasWhatItNeeds(InTile, InType);
}

const UItemType* UPlaceableSubsystem::GetGoods(const UPlaceableType& InType)
{
	const auto& Book = UCraftBook::Get();
	switch (InType.Kind)
	{
		case EPlaceableKind::Beehive:    return Book.FindItem(UCraftBook::HoneyId);
		case EPlaceableKind::CompostBin: return Book.FindItem(UCraftBook::CompostId);
		case EPlaceableKind::SapTap:     return Book.FindItem(UCraftBook::SapId);
		case EPlaceableKind::CrabPot:    return Book.FindItem(UCraftBook::CrabId);
		case EPlaceableKind::FruitTree:  return InType.Fruit;
		default:                         return nullptr;
	}
}

void UPlaceableSubsystem::AddAsItems(const FPlacedThing& InThing, FFarmInventory& OutItems)
{
	if (!InThing.Type) return;
	OutItems.Add(FItemKey::OfGoods(InThing.Type), 1);

	const auto& Book = UCraftBook::Get();
	if (const auto* Goods = GetGoods(*InThing.Type)) OutItems.Add(FItemKey::OfGoods(Goods), InThing.Amount);
	if (InThing.Type->Kind == EPlaceableKind::CompostBin) OutItems.Add(FItemKey::OfGoods(Book.FindItem(UCraftBook::RottenCropId)), InThing.Waiting);
	if (InThing.Type->Kind == EPlaceableKind::CrabPot) OutItems.Add(FItemKey::OfGoods(Book.FindItem(UCraftBook::BerriesId)), InThing.Waiting);
	const auto Made = Workshops::GetResult(InThing);
	OutItems.Add(Made.Item, Made.Count);
	if (InThing.Crop) OutItems.Add(PlaceableRules::IsJarReady(InThing) ? EItemKind::Preserves : EItemKind::Produce, InThing.Crop, 1);
}

void UPlaceableSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	if (bChangingTiles || !Things.Contains(InChange.Coordinates)) return;

	// Someone else changed the ground under a thing: it goes when the tile can no longer hold it.
	if (ResourceRules::CanStandOn(InChange.After) && InChange.After.HasFlag(ETileFlags::Occupied)) return;

	Things.Remove(InChange.Coordinates);
	Notify(InChange.Coordinates);
}

void UPlaceableSubsystem::HandleWorldReset()
{
	if (Things.IsEmpty()) return;
	Things.Reset();
	OnPlaceablesReset.Broadcast();
}

void UPlaceableSubsystem::SetThing(const FIntPoint& InTile, const FPlacedThing& InThing, const FTileChangeContext& InContext)
{
	Things.Add(InTile, InThing);
	SetOccupied(InTile, true, InContext);
	Notify(InTile);
}

void UPlaceableSubsystem::SetOccupied(const FIntPoint& InTile, bool bInOccupied, const FTileChangeContext& InContext)
{
	auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	if (!Tile) return;

	FTileMutation Mutation;
	Mutation.SetFlag(ETileFlags::Occupied, bInOccupied);
	// Planting only asks for farmland, so no field may stay under a thing.
	if (bInOccupied && Tile->Type == ETileType::Farmland) Mutation.SetType(ETileType::Dirt).SetWater(0);

	TGuardValue<bool> Guard(bChangingTiles, true);
	Tiles->MutateTile(InTile, Mutation, InContext);
}

void UPlaceableSubsystem::Notify(const FIntPoint& InTile) const
{
	const FIntPoint Changed[] = { InTile };
	OnPlaceablesChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}

int32 UPlaceableSubsystem::CountTrees(const FIntPoint& InTile) const
{
	const auto* ResourceWorld = Resources.Get();
	if (!ResourceWorld) return 0;

	int32 Trees = 0;
	for (const auto& Offset : PlaceableSubsystemPrivate::Sides) if (UCraftBook::Get().IsTree(ResourceWorld->FindResource(InTile + Offset))) ++Trees;
	return Trees;
}

int32 UPlaceableSubsystem::CountFlowers(const FIntPoint& InHive, EFarmSeason InSeason) const
{
	const auto* CropWorld = Crops.Get();
	if (!CropWorld) return 0;

	int32 Flowers = 0;
	for (const auto& Pair : CropWorld->GetCrops())
	{
		if (Pair.Value.Type && Pair.Value.Type->GrowsIn(InSeason) && PlaceableRules::IsFlowerOf(Pair.Key, InHive)) ++Flowers;
	}
	return Flowers;
}
