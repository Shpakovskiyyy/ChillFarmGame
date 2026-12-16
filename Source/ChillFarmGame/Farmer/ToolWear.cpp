#include "ToolWear.h"

FToolWear::FToolWear(int32 InMax)
	: Max(FMath::Max(InMax, 1))
	, Durability(FMath::Max(InMax, 1))
{
}

bool FToolWear::Use()
{
	if (IsBroken()) return false;
	--Durability;
	return true;
}

bool FToolWear::IsBroken() const
{
	return Durability <= 0;
}

int32 FToolWear::RepairCost() const
{
	return FMath::Max(Max - Durability, 0) * GoldPerMissingPoint;
}

void FToolWear::Repair()
{
	Durability = Max;
}
