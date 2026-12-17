#pragma once

#include "CoreMinimal.h"

// What the market stall charges for a stay. Pure numbers: days in, price out. Nothing in the game
// uses it yet.
namespace StallRent
{
	// The price of a full week of stall rent, and of each day left over after whole weeks.
	inline constexpr int32 WeekPrice = 300;
	inline constexpr int32 DayPrice = 50;

	// The rent for InDays days: whole weeks first (each cheaper per day than single days), then
	// single days for what is left. 0 or fewer days cost 0.
	CHILLFARMGAME_API int32 Rent(int32 InDays);
}
