#pragma once

#include "CoreMinimal.h"

// How many items fit in one stack, and how many slots a count takes. Pure rules, no world access.
namespace StorageStacks
{
	// The most items one stack holds.
	inline constexpr int32 MaxStack = 99;

	struct FStackAdd
	{
		int32 Count = 0;
		int32 Leftover = 0;
	};

	// Fills InCurrent up to MaxStack and returns what did not fit. A negative amount counts as 0.
	// A stack already above the limit stays as it is and the whole amount is left over.
	CHILLFARMGAME_API FStackAdd Add(int32 InCurrent, int32 InAmount);

	// How many stacks a count needs: count / MaxStack rounded up, 0 for a count of 0 or less.
	CHILLFARMGAME_API int32 GetSlotsNeeded(int32 InCount);
}
