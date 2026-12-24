#include "WeedRules.h"

#include "WeatherRules.h"


WeedRules::FDrain WeedRules::GetDrain(int32 InWeedyNeighbours)
{
	const int32 Count = FMath::Max(0, InWeedyNeighbours);

	FDrain Drain;
	Drain.Water = FMath::Min(Count * WaterPerNeighbour, MaxWater);
	Drain.Fertility = FMath::Min(Count * FertilityPerNeighbour, MaxFertility);
	return Drain;
}

bool WeedRules::GivesCompost(int32 InSeed, int32 InDay, const FIntPoint& InTile)
{
	const uint32 Tile = (static_cast<uint32>(InTile.X) * 73856093u) ^ (static_cast<uint32>(InTile.Y) * 19349663u);
	return WeatherRules::Roll01(InSeed, InDay, Tile ^ 0x57454544u) < 1.f / TilesPerCompost;
}
