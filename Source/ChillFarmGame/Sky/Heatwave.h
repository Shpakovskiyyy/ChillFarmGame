#pragma once

#include "CoreMinimal.h"

// How much extra water crops need in a heatwave. Purely a function of the run of hot days, so
// nothing is saved and a load gives the same result.
namespace Heatwave
{
	// A day this warm, in degrees Celsius, is a hot one. Summer has about one heatwave a year at this.
	inline constexpr int32 HotTemperature = 26;

	// A heatwave is this many hot days in a row or more.
	inline constexpr int32 HeatwaveDayCount = 3;

	// Water need is 1, plus this per hot day past the second, up to MaxWaterNeed.
	inline constexpr float NeedPerExtraHotDay = 0.25f;
	inline constexpr float MaxWaterNeed = 2.f;

	// Whether the run of hot days is a heatwave: HeatwaveDayCount or more in a row.
	CHILLFARMGAME_API bool IsHeatwave(int32 InHotDays);

	// The water need multiplier: 1, plus NeedPerExtraHotDay for each hot day past the second,
	// capped at MaxWaterNeed. A negative count counts as 0.
	CHILLFARMGAME_API float WaterNeed(int32 InHotDays);
}
