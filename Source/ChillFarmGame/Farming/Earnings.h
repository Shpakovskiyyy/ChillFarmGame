#pragma once

#include "CoreMinimal.h"

// A pure record of what the farmer earned on which day. Nothing in the game uses it yet.
struct CHILLFARMGAME_API FEarningsLedger
{
	TMap<int32, int32> Totals;

	// Adds to a day's total. A day below 1 or an amount of 0 or less is ignored.
	void Add(int32 InDay, int32 InAmount);

	// The day's total, 0 when the day has no entry.
	int32 TotalFor(int32 InDay) const;

	// The sum of the days from InFirstDay to InLastDay, both ends included.
	// First after last gives 0.
	int32 TotalBetween(int32 InFirstDay, int32 InLastDay) const;

	// The day with the highest total, the earliest day on a tie, 0 when empty.
	int32 BestDay() const;
};
