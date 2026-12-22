#include "Gathering.h"

#include "FarmCalendar.h"
#include "BerryRegrowth.h"
#include "CrabPot.h"
#include "Forage.h"
#include "SapTap.h"

void FGathering::AddBush(const FIntPoint& InTile, int32 InDay)
{
	BushLastPickDay.Add(InTile, InDay);
}

int32 FGathering::PickBush(const FIntPoint& InTile, int32 InDay)
{
	const int32* LastPickDay = BushLastPickDay.Find(InTile);
	if (LastPickDay == nullptr)
	{
		return 0;
	}

	const int32 Berries = BerryRegrowth::Berries(InDay - *LastPickDay);
	if (Berries > 0)
	{
		BushLastPickDay[InTile] = InDay;
	}
	return Berries;
}

void FGathering::SetTaps(int32 InTrees, int32 InDay)
{
	SapTrees = InTrees;
	SapRestartDay = InDay;
}

int32 FGathering::CollectSap(int32 InDay)
{
	const int32 Litres = SapTap::Litres(InDay - SapRestartDay, SapTrees);
	if (Litres > 0)
	{
		SapRestartDay = InDay;
	}
	return Litres;
}

void FGathering::SetPot(const FIntPoint& InTile, int32 InBait, int32 InDay)
{
	FGatheringPotEntry& Entry = Pots.Add(InTile);
	Entry = FGatheringPotEntry();
	Entry.Bait = InBait;
	Entry.LastCollectDay = InDay;
}

int32 FGathering::CollectPot(const FIntPoint& InTile, int32 InDay)
{
	FGatheringPotEntry* Entry = Pots.Find(InTile);
	if (Entry == nullptr)
	{
		return 0;
	}

	const int32 Crabs = CrabPot::Crabs(InDay - Entry->LastCollectDay, Entry->Bait);
	// The bait the pot has not used yet carries over; the count restarts from this day.
	Entry->Bait = CrabPot::BaitLeft(InDay - Entry->LastCollectDay, Entry->Bait);
	Entry->LastCollectDay = InDay;
	return Crabs;
}

int32 FGathering::ForageToday(int32 InDay, bool bRainedYesterday) const
{
	// EFarmSeason runs Spring..Winter in the same order as Forage's season numbers.
	return Forage::Count(static_cast<int32>(FarmCalendar::GetSeason(InDay)), bRainedYesterday);
}

void FGathering::Capture(FSavedGathering& OutSave) const
{
	OutSave.Bushes.Reset();
	OutSave.Pots.Reset();

	// Sorted by tile so the save is deterministic and older saves stay comparable.
	TArray<FIntPoint> BushTiles;
	BushLastPickDay.GetKeys(BushTiles);
	BushTiles.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X == B.X ? A.Y < B.Y : A.X < B.X;
	});
	for (const FIntPoint& Tile : BushTiles)
	{
		FSavedGatheringBush Saved;
		Saved.Coordinates = Tile;
		Saved.LastPickDay = BushLastPickDay[Tile];
		OutSave.Bushes.Add(Saved);
	}

	TArray<FIntPoint> PotTiles;
	Pots.GetKeys(PotTiles);
	PotTiles.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X == B.X ? A.Y < B.Y : A.X < B.X;
	});
	for (const FIntPoint& Tile : PotTiles)
	{
		const FGatheringPotEntry& Entry = Pots[Tile];
		FSavedGatheringPot Saved;
		Saved.Coordinates = Tile;
		Saved.Bait = Entry.Bait;
		Saved.LastCollectDay = Entry.LastCollectDay;
		OutSave.Pots.Add(Saved);
	}

	OutSave.SapTrees = SapTrees;
	OutSave.SapRestartDay = SapRestartDay;
}

void FGathering::Load(const FSavedGathering& InSave)
{
	BushLastPickDay.Reset();
	for (const FSavedGatheringBush& Saved : InSave.Bushes)
	{
		BushLastPickDay.Add(Saved.Coordinates, Saved.LastPickDay);
	}

	Pots.Reset();
	for (const FSavedGatheringPot& Saved : InSave.Pots)
	{
		FGatheringPotEntry& Entry = Pots.Add(Saved.Coordinates);
		Entry = FGatheringPotEntry();
		Entry.Bait = Saved.Bait;
		Entry.LastCollectDay = Saved.LastCollectDay;
	}

	SapTrees = InSave.SapTrees;
	SapRestartDay = InSave.SapRestartDay;
}
