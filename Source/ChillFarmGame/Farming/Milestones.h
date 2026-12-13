#pragma once

#include "CoreMinimal.h"

// Pure rules over a running total of gold earned: which milestone thresholds are reached and which
// one is next. No state, no world; callers keep the total.
namespace Milestones
{
	// How many thresholds (of 1000, 5000, 20000, 100000) InTotalEarned is at or above: 0 to 4.
	CHILLFARMGAME_API int32 GetReached(int32 InTotalEarned);

	// The first threshold not yet reached, or 0 when all four are.
	CHILLFARMGAME_API int32 GetNext(int32 InTotalEarned);
}
