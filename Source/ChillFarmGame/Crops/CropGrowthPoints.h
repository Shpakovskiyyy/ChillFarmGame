#pragma once

#include "CoreMinimal.h"

// How a crop feels: health from 0 (withered) to 100, stress from 0 (calm) to MaxStress.
struct FCropHealth
{
	int32 Health = 100;
	int32 Stress = 0;
};

// A growth-points model of crops: growth per night, stages, stress and health, harvest yield.
// Pure: they read numbers and return a result, nothing else.
namespace CropGrowthPoints
{
	// A night with a water factor below this is stressful; exactly this is comfortable.
	inline constexpr float ComfortableWaterFactor = 0.5f;

	// Stress stops here.
	inline constexpr int32 MaxStress = 10;

	// How much growth points a crop gains in one night. Water factor and sunlight are 0..1,
	// fertility is 0..100 percent; a negative base rate counts as 0.
	CHILLFARMGAME_API float GetNightlyGrowth(float InBaseRate, float InWaterFactor, int32 InFertilityPercent, float InSunlight01);

	// How much of the crop's health it is at: a crop is at most this healthy.
	inline constexpr int32 FullHealth = 100;

	// Which stage the total of growth points means: the number of thresholds at or below the total.
	// Thresholds are in rising order. No thresholds gives 0.
	CHILLFARMGAME_API int32 GetStage(float InTotalGrowth, TConstArrayView<float> InThresholds);

	// One night of weather: a dry night adds stress and costs health, a comfortable night relieves both.
	// A withered crop stays as it is.
	CHILLFARMGAME_API void ApplyNight(FCropHealth& InOutHealth, float InWaterFactor);

	// True when health has run out.
	CHILLFARMGAME_API bool IsWithered(const FCropHealth& InHealth);

	// BaseYield * Health / 100, halves up, at least 1 while the health is above 0.
	// A base yield of 0 or less, or health 0, gives 0.
	CHILLFARMGAME_API int32 GetHarvestYield(int32 InBaseYield, int32 InHealth);
}
