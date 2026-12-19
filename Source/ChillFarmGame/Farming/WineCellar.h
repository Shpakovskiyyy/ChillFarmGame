#pragma once

#include "CoreMinimal.h"

// What wine is worth after ageing in the cellar: every full week it matures a little more, up to a
// limit. A pure rule over a price and a number of days; nothing in the game uses it yet.
namespace WineCellar
{
	// How many days count as one step of ageing.
	inline constexpr int32 DaysPerStep = 7;

	// How much percent each full step of ageing adds, and the bonus the cellar can never exceed.
	inline constexpr int32 PercentPerStep = 10;
	inline constexpr int32 MaxBonusPercent = 50;

	// The value of a bottle after InDays of ageing: 10 percent more per full 7 days, at most 50
	// percent more, rounded down. A price of 0 or less gives 0; negative days count as 0.
	CHILLFARMGAME_API int32 Value(int32 InBasePrice, int32 InDays);
}
