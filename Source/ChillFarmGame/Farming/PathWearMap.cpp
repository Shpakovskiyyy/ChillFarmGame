#include "PathWearMap.h"

#include "PathWear.h"


bool FPathWearMap::Step(const FIntPoint& InTile)
{
	int32& Value = Wear.FindOrAdd(InTile);
	const auto bBefore = PathWear::IsTrodden(Value);
	Value = PathWear::AfterStep(Value);
	return !bBefore && PathWear::IsTrodden(Value);
}

bool FPathWearMap::PassNight()
{
	auto bHealed = false;
	for (auto It = Wear.CreateIterator(); It; ++It)
	{
		const auto bBefore = PathWear::IsTrodden(It.Value());
		It.Value() = PathWear::AfterNight(It.Value());
		bHealed |= bBefore && !PathWear::IsTrodden(It.Value());
		if (It.Value() <= PathWear::MinWear) It.RemoveCurrent();
	}
	return bHealed;
}

bool FPathWearMap::Clear(const FIntPoint& InTile)
{
	const auto bBefore = IsTrodden(InTile);
	Wear.Remove(InTile);
	return bBefore;
}

void FPathWearMap::Set(const FIntPoint& InTile, int32 InWear)
{
	const int32 Value = FMath::Clamp(InWear, PathWear::MinWear, PathWear::MaxWear);
	if (Value > PathWear::MinWear)
	{
		Wear.Add(InTile, Value);
	}
	else
	{
		Wear.Remove(InTile);
	}
}

bool FPathWearMap::IsTrodden(const FIntPoint& InTile) const
{
	return PathWear::IsTrodden(Get(InTile));
}
