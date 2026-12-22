#include "MineRun.h"

#include "OreHits.h"
#include "GemValue.h"
#include "ClayDig.h"

int32 FMineRun::AddRock(int32 InSize)
{
	return AddGemRock(InSize, 0, 0);
}

int32 FMineRun::AddGemRock(int32 InSize, int32 InCarats, int32 InClarity)
{
	FMineSavedRock Rock;
	Rock.Size = InSize;
	Rock.Carats = InCarats;
	Rock.Clarity = InClarity;
	return Rocks.Add(MoveTemp(Rock));
}

bool FMineRun::Strike(int32 InIndex, int32 InPickTier, FToolWear& InWear)
{
	if (!Rocks.IsValidIndex(InIndex)) return false;
	if (InWear.IsBroken()) return false;

	FMineSavedRock& Rock = Rocks[InIndex];
	if (Rock.bBroken) return false;

	// A valid strike wears the pick by 1; the pick may break on this very strike.
	InWear.Use();
	++Rock.Hits;

	if (Rock.Hits >= OreHits::Hits(Rock.Size, InPickTier))
	{
		Rock.bBroken = true;
		return true;
	}
	return false;
}

int32 FMineRun::HaulValue() const
{
	int32 Total = 0;
	for (const FMineSavedRock& Rock : Rocks)
		if (Rock.bBroken) Total += GemValue::Value(Rock.Carats, Rock.Clarity);
	return Total;
}

int32 FMineRun::DigClay(int32 InShovelLevel, bool bNearWater)
{
	const int32 Dug = ClayDig::Clay(InShovelLevel, bNearWater);
	Clay += Dug;
	return Dug;
}

void FMineRun::Capture(FMineRunSave& OutSave) const
{
	OutSave.Rocks = Rocks;
	OutSave.Clay = Clay;
}

void FMineRun::Apply(const FMineRunSave& InSave)
{
	Rocks = InSave.Rocks;
	Clay = InSave.Clay;
}
