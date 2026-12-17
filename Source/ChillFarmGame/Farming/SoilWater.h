#pragma once

#include "CoreMinimal.h"
#include "TileData.h"
#include "SoilWater.generated.h"

// The water level a crop wants: below Min it is thirsty, above Max it is waterlogged.
USTRUCT()
struct FSoilWaterRange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	int32 Min = 40;

	UPROPERTY(EditAnywhere)
	int32 Max = 80;
};

// The rules for the water a tile of soil holds, 0 to 100. Pure: they read numbers and return a result, nothing else.
namespace SoilWater
{
	inline constexpr int32 MaxLevel = 100;

	// Add an amount (may be negative) to a level, clamped to 0..100.
	CHILLFARMGAME_API int32 Add(int32 InLevel, int32 InAmount);

	// How much water the soil loses in one night: how fast the soil type dries, slowed by its generated moisture.
	CHILLFARMGAME_API int32 GetEvaporation(ETileType InSoil, int32 InMoisturePercent);

	// Take one night of evaporation off a level, never below 0.
	CHILLFARMGAME_API int32 Evaporate(int32 InLevel, ETileType InSoil, int32 InMoisturePercent);

	// How well a level suits a crop, 0 to 1: 1 inside the range, below Min it grows with the level,
	// above Max it falls in a straight line to 0 at MaxLevel.
	CHILLFARMGAME_API float GetWaterFactor(int32 InLevel, const FSoilWaterRange& InRange);
}
