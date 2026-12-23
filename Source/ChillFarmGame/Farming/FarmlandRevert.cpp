#include "FarmlandRevert.h"

#include "CropSubsystem.h"
#include "TileGrid.h"
#include "TileWorldSubsystem.h"
#include "WeedVisuals.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"


namespace FarmlandRevertPrivate
{
	TAutoConsoleVariable<int32> CVarNightsToDirt(
		TEXT("CFG.Farming.NeglectedNightsToDirt"),
		3,
		TEXT("Neglected nights in a row (no crop, dry soil) before farmland reverts to dirt."));

	TAutoConsoleVariable<int32> CVarNightsToGrass(
		TEXT("CFG.Farming.NeglectedNightsToGrass"),
		5,
		TEXT("Neglected nights before reverted dirt turns into grass."));

	TAutoConsoleVariable<int32> CVarNightsToWeeds(
		TEXT("CFG.Farming.NeglectedNightsToWeeds"),
		2,
		TEXT("Neglected nights on farmland before it grows weeds."));
}


namespace FarmlandRevert
{
	int32 GetNightsToDirt()
	{
		return FarmlandRevertPrivate::CVarNightsToDirt.GetValueOnGameThread();
	}

	int32 GetNightsToGrass()
	{
		return FarmlandRevertPrivate::CVarNightsToGrass.GetValueOnGameThread();
	}

	int32 GetNightsToWeeds()
	{
		return FarmlandRevertPrivate::CVarNightsToWeeds.GetValueOnGameThread();
	}

	FTileMutation MakeRevertToDirt()
	{
		// Only the surface changes, like TileFarming::MakeTill: the land keeps its fertility and moisture.
		return FTileMutation().SetType(ETileType::Dirt);
	}

	FTileMutation MakeRevertToGrass()
	{
		return FTileMutation().SetType(ETileType::Grass);
	}
}


void UFarmlandRevertSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	auto* CropWorld = Collection.InitializeDependency<UCropSubsystem>();
	if (Tiles && CropWorld) Bind(*Tiles, *CropWorld);
}

void UFarmlandRevertSubsystem::Deinitialize()
{
	UnbindFromTileWorld();
	Tracked.Reset();
	Super::Deinitialize();
}

void UFarmlandRevertSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Visuals = InWorld.SpawnActor<AWeedVisuals>(Params);
	if (Visuals) Visuals->Bind(*this);
}

void UFarmlandRevertSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops)
{
	if (TileWorld.Get() == &InTileWorld && Crops.Get() == &InCrops) return;
	UnbindFromTileWorld();

	TileWorld = &InTileWorld;
	Crops = &InCrops;
	InTileWorld.OnWorldCleared.AddUObject(this, &UFarmlandRevertSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UFarmlandRevertSubsystem::HandleWorldReset);
	// Tilling, building and planting change where the weeds are without touching the counts.
	InTileWorld.OnTilesChanged.AddUObject(this, &UFarmlandRevertSubsystem::HandleTilesChanged);
	InCrops.OnCropsChanged.AddUObject(this, &UFarmlandRevertSubsystem::HandleTilesChanged);
}

int32 UFarmlandRevertSubsystem::ProcessOvernight()
{
	auto* Tiles = TileWorld.Get();
	const auto* CropWorld = Crops.Get();
	if (!Tiles) return 0;

	const auto& Grid = Tiles->GetGrid();
	const auto AllTiles = Grid.GetTiles();
	if (AllTiles.IsEmpty()) return 0;

	// Entries whose tile no longer matches their stage (tilled, built on, flooded, off-grid) are dropped.
	DropStaleEntries(Grid);

	// Dirt entries first, before the farmland pass: they only ever count nights that have passed,
	// so a tile that becomes dirt tonight starts its dirt count at zero and is counted again tomorrow.
	// Dirt can never be watered (TileFarming::CanWater needs Farmland) and never holds a crop
	// (UCropSubsystem removes it from a non-farmland tile), so these entries only ever grow.
	const auto NightsToGrass = FarmlandRevert::GetNightsToGrass();
	TArray<FIntPoint> DirtEntries;
	Tracked.GetKeys(DirtEntries);
	TArray<FIntPoint> ToGrass;
	for (const auto& Point : DirtEntries)
	{
		auto* Entry = Tracked.Find(Point);
		if (!Entry || Entry->Stage != EFarmlandRevertStage::Dirt) continue;

		++Entry->Nights;
		if (Entry->Nights < NightsToGrass) continue;

		ToGrass.Add(Point);
		Tracked.Remove(Point);
	}

	// Any water left in the soil or a crop resets the count. Only empty, dry nights count.
	const auto NightsToDirt = FarmlandRevert::GetNightsToDirt();
	TArray<FIntPoint> ToDirt;
	for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
	{
		const auto& Tile = AllTiles[Index];
		if (Tile.Type != ETileType::Farmland) continue;

		const auto Point = Grid.GetLayout().ToTile(Index);
		const auto bCared = Tile.IsWet() || (CropWorld && CropWorld->HasCrop(Point));
		if (bCared)
		{
			Tracked.Remove(Point);
			continue;
		}

		auto& Entry = Tracked.FindOrAdd(Point);
		++Entry.Nights;
		if (Entry.Nights < NightsToDirt) continue;

		ToDirt.Add(Point);
		Entry = FarmlandRevert::FNeglectedTile{ EFarmlandRevertStage::Dirt, 0 };
	}

	int32 Changed = 0;
	if (!ToDirt.IsEmpty() || !ToGrass.IsEmpty())
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Simulation;
		Context.Step = FarmlandRevert::RevertStep;
		Context.Instigator = this;

		if (!ToDirt.IsEmpty()) Changed += Tiles->MutateTiles(ToDirt, FarmlandRevert::MakeRevertToDirt(), Context);
		if (!ToGrass.IsEmpty()) Changed += Tiles->MutateTiles(ToGrass, FarmlandRevert::MakeRevertToGrass(), Context);
	}

	OnWeedsChanged.Broadcast();
	return Changed;
}

void UFarmlandRevertSubsystem::SetTracked(const TMap<FIntPoint, FarmlandRevert::FNeglectedTile>& InTracked)
{
	Tracked = InTracked;
	OnWeedsChanged.Broadcast();
}

TArray<FIntPoint> UFarmlandRevertSubsystem::GetWeedyTiles() const
{
	TArray<FIntPoint> Weedy;
	for (const auto& Pair : Tracked) if (HasWeeds(Pair.Key)) Weedy.Add(Pair.Key);
	return Weedy;
}

int32 UFarmlandRevertSubsystem::CountWeedsBeside(const FIntPoint& InTile) const
{
	int32 Count = 0;
	for (int32 Y = -1; Y <= 1; ++Y)
	{
		for (int32 X = -1; X <= 1; ++X)
		{
			const FIntPoint Offset(X, Y);
			if (Offset != FIntPoint::ZeroValue && HasWeeds(InTile + Offset)) ++Count;
		}
	}
	return Count;
}

bool UFarmlandRevertSubsystem::ClearWeeds(const FIntPoint& InTile)
{
	// Dirt without its count would stay bare for good: nothing would bring the grass back.
	if (!HasWeeds(InTile) || Tracked[InTile].Stage != EFarmlandRevertStage::Farmland) return false;

	Tracked.Remove(InTile);
	OnWeedsChanged.Broadcast();
	return true;
}

bool UFarmlandRevertSubsystem::HasWeeds(const FIntPoint& InTile) const
{
	const auto* Entry = Tracked.Find(InTile);
	if (!Entry) return false;

	const auto* Tiles = TileWorld.Get();
	if (!Tiles) return false;

	// The entry only speaks for the tile it was tracked against: tilled, built on or off-grid, it
	// says nothing about that tile now.
	const auto* Tile = Tiles->GetGrid().FindTile(InTile);
	if (!Tile) return false;
	const ETileType Expected = Entry->Stage == EFarmlandRevertStage::Dirt ? ETileType::Dirt : ETileType::Farmland;
	if (Tile->Type != Expected || Tile->HasFlag(ETileFlags::Occupied)) return false;

	// Dirt is all weeds, as long as it is dirt.
	if (Entry->Stage == EFarmlandRevertStage::Dirt) return true;

	// A tile with a crop is cared for, even before the night drops its entry.
	const auto* CropWorld = Crops.Get();
	if (CropWorld && CropWorld->HasCrop(InTile)) return false;

	return Entry->Nights >= FarmlandRevert::GetNightsToWeeds();
}

void UFarmlandRevertSubsystem::DropStaleEntries(const FTileGrid& InGrid)
{
	if (Tracked.IsEmpty()) return;

	TArray<FIntPoint> Stale;
	for (const auto& Pair : Tracked)
	{
		const ETileType Expected = Pair.Value.Stage == EFarmlandRevertStage::Dirt ? ETileType::Dirt : ETileType::Farmland;
		const auto* Tile = InGrid.FindTile(Pair.Key);
		if (!Tile || Tile->Type != Expected) Stale.Add(Pair.Key);
	}

	for (const auto& Point : Stale) Tracked.Remove(Point);
}

void UFarmlandRevertSubsystem::HandleWorldReset()
{
	Tracked.Reset();
	OnWeedsChanged.Broadcast();
}

void UFarmlandRevertSubsystem::HandleTilesChanged(TConstArrayView<FIntPoint> InTiles)
{
	for (const auto& Tile : InTiles)
	{
		if (!Tracked.Contains(Tile)) continue;
		OnWeedsChanged.Broadcast();
		return;
	}
}

void UFarmlandRevertSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
		Tiles->OnTilesChanged.RemoveAll(this);
	}
	if (auto* CropWorld = Crops.Get()) CropWorld->OnCropsChanged.RemoveAll(this);
	TileWorld.Reset();
	Crops.Reset();
}
