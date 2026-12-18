#pragma once

#include "CoreMinimal.h"

// How much a shipping streak pays on top of a sale. Pure rules over the day counts; nothing here
// knows about the world, so the wiring (what counts as a streak) is decided elsewhere.
namespace ShippingStreak
{
	// The extra percent per day in a row after the first.
	inline constexpr int32 PercentPerStreakDay = 2;

	// The most the streak can add, however long it runs.
	inline constexpr int32 MaxBonusPercent = 20;

	// The bonus percent for a streak: PercentPerStreakDay for every day in a row after the first,
	// capped at MaxBonusPercent. A streak of 0 or 1 days pays nothing; negative counts as 0.
	CHILLFARMGAME_API int32 BonusPercent(int32 InDays);

	// Value plus the streak bonus, as a whole number: value + value * percent / 100. A negative
	// value counts as 0, so the result is never below 0.
	CHILLFARMGAME_API int32 Apply(int32 InValue, int32 InDays);
}
