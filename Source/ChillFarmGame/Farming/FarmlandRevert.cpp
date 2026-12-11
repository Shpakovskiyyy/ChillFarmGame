#include "FarmlandRevert.h"

#include "CropSubsystem.h"
#include "TileGrid.h"
#include "TileWorldSubsystem.h"

#include "HAL/IConsoleManager.h"


namespace FarmlandRevertPrivate
{
	TAutoConsoleVariable<int32> CVarNightsToDirt(
		TEXT("CFG.Farming.NeglectedNightsToDirt"),
		3,
		TEXT("Neglected nights in a row (no crop, not watered) before farmland reverts to dirt."));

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

void UFarmlandRevertSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops)
{
	if (TileWorld.Get() == &InTileWorld && Crops.Get() == &InCrops) return;
	UnbindFromTileWorld();

	TileWorld = &InTileWorld;
	Crops = &InCrops;
	InTileWorld.OnWorldCleared.AddUObject(this, &UFarmlandRevertSubsystem::HandleWorldReset);
	InTileWorld.OnWorldRebuilt.AddUObject(this, &UFarmlandRevertSubsystem::HandleWorldReset);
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

	// Every farmland tile of the grid: a day with water (the Watered flag, set by the player or rain
	// alike) or a crop resets its count; an empty dry night adds one, and enough of them in a row revert it.
	const auto NightsToDirt = FarmlandRevert::GetNightsToDirt();
	TArray<FIntPoint> ToDirt;
	for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
	{
		const auto& Tile = AllTiles[Index];
		if (Tile.Type != ETileType::Farmland) continue;

		const FIntPoint Point = Grid.GetLayout().ToTile(Index);
		const bool bCared = Tile.HasFlag(ETileFlags::Watered) || (CropWorld && CropWorld->HasCrop(Point));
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

	return Changed;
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
	if (Tile->Type != Expected) return false;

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
}

void UFarmlandRevertSubsystem::UnbindFromTileWorld()
{
	if (auto* Tiles = TileWorld.Get())
	{
		Tiles->OnWorldCleared.RemoveAll(this);
		Tiles->OnWorldRebuilt.RemoveAll(this);
	}
	TileWorld.Reset();
	Crops.Reset();
}
