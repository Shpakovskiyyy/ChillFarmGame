#include "WildSubsystem.h"

#include "ClayDig.h"
#include "CraftBook.h"
#include "Forage.h"
#include "ItemType.h"
#include "Mushrooms.h"
#include "ResourceRules.h"
#include "ResourceSubsystem.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "WildVisuals.h"

#include "Engine/World.h"
#include "Math/RandomStream.h"

DEFINE_LOG_CATEGORY_STATIC(LogWild, Log, All);


namespace WildSubsystemPrivate
{
	const FName BushId(TEXT("Bush"));

	// Tries per thing to be found: most of the land around a farm is free.
	constexpr int32 TriesPerForage = 20;
	constexpr int32 TriesPerMushroomSpot = 40;
	// Banks are few.
	constexpr int32 TriesPerClaySpot = 400;

	const FIntPoint Around[] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
}


bool UWildSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UWildSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	auto* ResourceWorld = Collection.InitializeDependency<UResourceSubsystem>();
	if (Tiles && ResourceWorld) Bind(*Tiles, *ResourceWorld);
}

void UWildSubsystem::Deinitialize()
{
	Unbind();
	Super::Deinitialize();
}

void UWildSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Visuals = InWorld.SpawnActor<AWildVisuals>(Params);
	if (Visuals) Visuals->Bind(*this);
}

void UWildSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UResourceSubsystem& InResources)
{
	Unbind();
	TileWorld = &InTileWorld;
	Resources = &InResources;
	InTileWorld.OnTileChanged.AddUObject(this, &UWildSubsystem::HandleTileChanged);
	InTileWorld.OnWorldCleared.AddUObject(this, &UWildSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UWildSubsystem::HandleWorldReset);
	InResources.OnResourcesChanged.AddUObject(this, &UWildSubsystem::HandleResourcesChanged);
	InResources.OnResourcesReset.AddUObject(this, &UWildSubsystem::HandleWorldReset);
}

void UWildSubsystem::Unbind()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnTileChanged.RemoveAll(this);
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	if (auto* ResourceWorld = Resources.Get())
	{
		ResourceWorld->OnResourcesChanged.RemoveAll(this);
		ResourceWorld->OnResourcesReset.RemoveAll(this);
	}
	TileWorld.Reset();
	Resources.Reset();
}

void UWildSubsystem::NoteFelled(const FIntPoint& InTile, float InGrowth)
{
	if (WildRules::IsSapling(InGrowth)) Felled.Remove(InTile);
	else Felled.Add(InTile, Today);
}

int32 UWildSubsystem::GetBerries(const FIntPoint& InTile) const
{
	const auto* ResourceWorld = Resources.Get();
	const auto* Resource = ResourceWorld ? ResourceWorld->FindResource(InTile) : nullptr;
	if (!Resource || !Resource->Type || Resource->Type->GetResourceId() != WildSubsystemPrivate::BushId) return 0;
	if (!WildRules::BearsBerries(Resource->Seed)) return 0;

	const auto* Day = Picked.Find(InTile);
	return WildRules::GetBerries(Day ? TOptional<int32>(*Day) : TOptional<int32>(), Today, FarmCalendar::GetSeason(Today));
}

FWildPick UWildSubsystem::FindPick(const FIntPoint& InTile, int32 InHoeLevel) const
{
	const auto& Book = UCraftBook::Get();
	FWildPick Found;
	if (const auto* Kind = Forage.Find(InTile))
	{
		const auto bClay = *Kind == EForageKind::Clay;
		Found.Item = Book.FindItem(bClay ? UCraftBook::ClayId : *Kind == EForageKind::Mushroom ? UCraftBook::MushroomId : UCraftBook::HerbsId);
		Found.Count = bClay ? ClayDig::Clay(InHoeLevel, true) : 1;
	}
	else if (const int32 Berries = GetBerries(InTile); Berries > 0)
	{
		Found.Item = Book.FindItem(UCraftBook::BerriesId);
		Found.Count = Berries;
	}
	return Found;
}

FWildPick UWildSubsystem::Pick(const FIntPoint& InTile, int32 InHoeLevel)
{
	const auto Found = FindPick(InTile, InHoeLevel);
	if (!Found.IsValid()) return Found;

	if (!Forage.Remove(InTile)) Picked.Add(InTile, Today);
	const FIntPoint Changed[] = { InTile };
	OnWildChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
	return Found;
}

void UWildSubsystem::StartDay(int32 InDay, int32 InSeed, bool bInRainedYesterday, TOptional<FIntPoint> InFarmerTile)
{
	Today = InDay;

	// A copy of the tiles: growing a tree changes resources, and listeners may look here.
	TArray<TPair<FIntPoint, int32>> Trees;
	for (const auto& Pair : Felled) Trees.Emplace(Pair.Key, Pair.Value);
	for (const auto& Tree : Trees) if (!GrowTree(Tree.Key, Tree.Value, true, InFarmerTile)) Felled.Remove(Tree.Key);

	// A bush that is full again is like one nobody ever picked.
	const auto Full = WildRules::GetBerries({}, Today, EFarmSeason::Spring);
	for (auto It = Picked.CreateIterator(); It; ++It) if (WildRules::GetBerries(It->Value, Today, EFarmSeason::Spring) >= Full) It.RemoveCurrent();

	Forage.Reset();
	if (InFarmerTile.IsSet()) SpawnForage(InSeed, bInRainedYesterday, InFarmerTile.GetValue());
	UE_LOG(LogWild, Log, TEXT("Day %d: %d felled trees growing back, %d bushes refilling, %d things to forage"), Today, Felled.Num(), Picked.Num(), Forage.Num());
	OnWildChanged.Broadcast({});
}

bool UWildSubsystem::GrowTree(const FIntPoint& InTile, int32 InFelledDay, bool bInMayComeUp, TOptional<FIntPoint> InFarmerTile)
{
	auto* ResourceWorld = Resources.Get();
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	// A rock may be where the tree was when the save is from another map.
	if (!ResourceWorld || !Tile || !UCraftBook::Get().IsTree(ResourceWorld->FindGenerated(InTile))) return false;

	const auto Stage = TreeRegrowth::GetStage(TreeRegrowth::CountGrowingDays(InFelledDay, Today));
	const auto Size = WildRules::GetSize(Stage);
	if (ResourceWorld->HasResource(InTile))
	{
		// A whole tree where the stump should be: another map, or the land was made anew.
		if (Stage == ETreeGrowth::Stump) return false;
		ResourceWorld->SetGrowth(InTile, Size);
		return Stage != ETreeGrowth::Grown;
	}

	// The farmer uses the ground for something else now, or a building came close to it.
	if (ResourceWorld->IsTreeless(InTile)) return false;
	if (!ResourceRules::CanStandOn(*Tile) || Tile->HasFlag(ETileFlags::Occupied) || ResourceWorld->GetKeepClear().Contains(InTile)) return false;
	if (Stage == ETreeGrowth::Stump || !bInMayComeUp) return true;

	// Not into the farmer, and not right beside them. It comes up on another morning.
	if (InFarmerTile.IsSet())
	{
		const auto Offset = InTile - InFarmerTile.GetValue();
		if (FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)) <= 1) return true;
	}

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::Simulation;
	Context.Step = TEXT("Regrowth");
	Context.Instigator = this;
	return ResourceWorld->Regrow(InTile, Size, Context) && Stage != ETreeGrowth::Grown;
}

void UWildSubsystem::SpawnForage(int32 InSeed, bool bInRainedYesterday, const FIntPoint& InCentre)
{
	using namespace WildSubsystemPrivate;

	FRandomStream Random(static_cast<int32>(HashCombineFast(MurmurFinalize32(static_cast<uint32>(InSeed)), static_cast<uint32>(Today))));
	const auto FindSpot = [this, &Random, &InCentre](FIntPoint& OutTile, EForageKind InKind)
	{
		constexpr int32 Reach = WildRules::ForageMaxDistance;
		const int32 X = Random.RandRange(-Reach, Reach);
		const int32 Y = Random.RandRange(-Reach, Reach);
		const int32 DistanceSquared = X * X + Y * Y;
		OutTile = InCentre + FIntPoint(X, Y);
		return DistanceSquared >= FMath::Square(WildRules::ForageMinDistance) && DistanceSquared <= FMath::Square(Reach) && CanLieOn(OutTile, InKind);
	};

	const auto Season = FarmCalendar::GetSeason(Today);
	const int32 Wanted = ::Forage::Count(static_cast<int32>(Season), bInRainedYesterday);
	FIntPoint Tile;
	for (int32 Try = 0; Try < Wanted * TriesPerForage && Forage.Num() < Wanted; ++Try) if (FindSpot(Tile, EForageKind::Herbs)) Forage.Add(Tile, EForageKind::Herbs);

	const int32 Chance = Mushrooms::GetSpawnChancePercent(Season, bInRainedYesterday);
	int32 Spots = 0;
	for (int32 Try = 0; Try < WildRules::MushroomSpots * TriesPerMushroomSpot && Spots < WildRules::MushroomSpots; ++Try)
	{
		if (!FindSpot(Tile, EForageKind::Mushroom) || !IsNextToTree(Tile)) continue;
		++Spots;
		if (Random.RandRange(1, 100) <= Chance) Forage.Add(Tile, EForageKind::Mushroom);
	}

	int32 Clay = 0;
	for (int32 Try = 0; Try < WildRules::ClaySpots * TriesPerClaySpot && Clay < WildRules::ClaySpots; ++Try)
	{
		if (!FindSpot(Tile, EForageKind::Clay) || !IsNextToWater(Tile)) continue;
		Forage.Add(Tile, EForageKind::Clay);
		++Clay;
	}
}

bool UWildSubsystem::CanLieOn(const FIntPoint& InTile, EForageKind InKind) const
{
	const auto* Tiles = TileWorld.Get();
	const auto* Tile = Tiles ? Tiles->GetGrid().FindTile(InTile) : nullptr;
	return Tile && ResourceRules::CanStandOn(*Tile) && !Tile->HasFlag(ETileFlags::Occupied) && !Forage.Contains(InTile)
		&& (Tile->Type == ETileType::Grass || Tile->Type == ETileType::Dirt || (InKind == EForageKind::Clay && Tile->Type == ETileType::Sand));
}

bool UWildSubsystem::IsNextToTree(const FIntPoint& InTile) const
{
	const auto* ResourceWorld = Resources.Get();
	if (!ResourceWorld) return false;
	for (const auto& Offset : WildSubsystemPrivate::Around) if (UCraftBook::Get().IsTree(ResourceWorld->FindResource(InTile + Offset))) return true;
	return false;
}

bool UWildSubsystem::IsNextToWater(const FIntPoint& InTile) const
{
	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return false;

	for (const auto& Offset : WildSubsystemPrivate::Around)
	{
		const auto* Tile = Tiles->GetGrid().FindTile(InTile + Offset);
		if (Tile && Tile->Type == ETileType::Water) return true;
	}
	return false;
}

void UWildSubsystem::CaptureTo(FSavedWild& OutSaved) const
{
	OutSaved = FSavedWild();
	for (const auto& Pair : Felled) OutSaved.Felled.Add({ Pair.Key, Pair.Value });
	for (const auto& Pair : Picked) OutSaved.Picked.Add({ Pair.Key, Pair.Value });
	for (const auto& Pair : Forage) OutSaved.Forage.Add({ Pair.Key, Pair.Value });

	// The same state always gives the same save.
	auto ByCoordinates = [](const auto& A, const auto& B)
	{
		return A.Coordinates.Y != B.Coordinates.Y ? A.Coordinates.Y < B.Coordinates.Y : A.Coordinates.X < B.Coordinates.X;
	};
	OutSaved.Felled.Sort(ByCoordinates);
	OutSaved.Picked.Sort(ByCoordinates);
	OutSaved.Forage.Sort(ByCoordinates);
}

void UWildSubsystem::Restore(const FSavedWild& InSaved, int32 InDay)
{
	// A load in the middle of play: a tree that is half grown now may be whole in the save.
	if (auto* ResourceWorld = Resources.Get()) for (const auto& Pair : Felled) ResourceWorld->SetGrowth(Pair.Key, 1.f);

	Today = FMath::Max(1, InDay);
	Felled.Reset();
	Picked.Reset();
	Forage.Reset();

	// The save has its tile as Occupied again, which brought the whole tree back.
	for (const auto& Saved : InSaved.Felled) if (GrowTree(Saved.Coordinates, Saved.Day, false, {})) Felled.Add(Saved.Coordinates, Saved.Day);
	for (const auto& Saved : InSaved.Picked) Picked.Add(Saved.Coordinates, Saved.Day);
	for (const auto& Saved : InSaved.Forage) if (CanLieOn(Saved.Coordinates, Saved.Kind)) Forage.Add(Saved.Coordinates, Saved.Kind);
	UE_LOG(LogWild, Log, TEXT("Restored day %d: %d of %d felled trees, %d picked bushes, %d of %d forage"), Today, Felled.Num(), InSaved.Felled.Num(),
		Picked.Num(), Forage.Num(), InSaved.Forage.Num());
	OnWildChanged.Broadcast({});
}

void UWildSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	// Tilled or built on: what lay there is gone.
	if (!Forage.Contains(InChange.Coordinates)) return;
	if (ResourceRules::CanStandOn(InChange.After) && !InChange.After.HasFlag(ETileFlags::Occupied)) return;

	Forage.Remove(InChange.Coordinates);
	const FIntPoint Changed[] = { InChange.Coordinates };
	OnWildChanged.Broadcast(TConstArrayView<FIntPoint>(Changed));
}

void UWildSubsystem::HandleResourcesChanged(TConstArrayView<FIntPoint> InTiles)
{
	OnWildChanged.Broadcast(InTiles);
}

void UWildSubsystem::HandleWorldReset()
{
	Felled.Reset();
	Picked.Reset();
	Forage.Reset();
	OnWildChanged.Broadcast({});
}
