#include "WeedRules.h"


WeedRules::FDrain WeedRules::GetDrain(int32 InWeedyNeighbours)
{
	const int32 Count = FMath::Max(0, InWeedyNeighbours);

	FDrain Drain;
	Drain.Water = FMath::Min(Count * WaterPerNeighbour, MaxWater);
	Drain.Fertility = FMath::Min(Count * FertilityPerNeighbour, MaxFertility);
	return Drain;
}
