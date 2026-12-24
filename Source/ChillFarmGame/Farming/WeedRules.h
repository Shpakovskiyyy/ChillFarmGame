#pragma once

#include "CoreMinimal.h"


// What weeds take from a crop beside them, and what pulling them gives. Pure rules: numbers in, an answer out.
// Weeds never hurt a crop themselves (D52): it only finds less water and food in its soil.
namespace WeedRules
{
	// Soil water one weedy neighbour takes in a night, and the most that all of them take.
	inline constexpr int32 WaterPerNeighbour = 3;
	inline constexpr int32 MaxWater = 12;

	// The same for fertility.
	inline constexpr int32 FertilityPerNeighbour = 1;
	inline constexpr int32 MaxFertility = 2;

	struct FDrain
	{
		int32 Water = 0;
		int32 Fertility = 0;
	};

	// InWeedyNeighbours: how many of the eight tiles around the crop have weeds.
	CHILLFARMGAME_API FDrain GetDrain(int32 InWeedyNeighbours);

	// One pulled tile in this many gives a compost: weeds are worth as much as crops in the compost bin.
	inline constexpr int32 TilesPerCompost = 3;

	// Whether the weeds on this tile give a compost when pulled today. Decided by the world seed, the day and the
	// tile only, so loading a save does not roll again.
	CHILLFARMGAME_API bool GivesCompost(int32 InSeed, int32 InDay, const FIntPoint& InTile);
}
