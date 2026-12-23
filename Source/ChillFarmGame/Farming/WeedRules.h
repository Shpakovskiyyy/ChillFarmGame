#pragma once

#include "CoreMinimal.h"


// What weeds take from a crop beside them. Pure rules: they take a number and return a number.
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
}
