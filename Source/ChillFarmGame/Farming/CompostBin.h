#pragma once

#include "CoreMinimal.h"

// Rotten crops go into the bin and turn into compost days later. The bin is plain state:
// rules are free functions, the game holds the state and applies them at night.
struct FCompostBin
{
	int32 Waiting = 0;
	int32 Ready = 0;
	int32 Days = 0;
};

namespace CompostBin
{
	// Rotten crops needed for one batch of compost.
	inline constexpr int32 ItemsPerCompost = 3;

	// Nights the waiting crops need before a batch turns into compost.
	inline constexpr int32 DaysPerBatch = 2;

	// Most rotten crops the bin holds at once.
	inline constexpr int32 MaxWaiting = 30;

	// How many crops were accepted: never past MaxWaiting, a negative count counts as 0.
	CHILLFARMGAME_API int32 Add(FCompostBin& InOutBin, int32 InCount);

	// One night: with enough waiting crops the days count rises, and every DaysPerBatch nights
	// one batch turns into compost. At most one batch a night. Below ItemsPerCompost, Days is 0.
	CHILLFARMGAME_API void Night(FCompostBin& InOutBin);

	// The finished compost, taken whole. The bin is left empty of Ready.
	CHILLFARMGAME_API int32 TakeAll(FCompostBin& InOutBin);
}
