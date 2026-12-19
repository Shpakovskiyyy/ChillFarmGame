#pragma once

#include "CoreMinimal.h"

// How much village reputation is worth as a rank. Pure numbers: nothing here holds state or
// touches the world, so any caller can ask the same question and get the same answer.
namespace VillageRank
{
	// The reputation each rank starts at, low to high: rank 0 at 0, rank 4 at 1000.
	inline const TArray<int32>& RankThresholds()
	{
		static const TArray<int32> Thresholds = { 0, 100, 300, 600, 1000 };
		return Thresholds;
	}

	// The rank a reputation reaches. Negative reputation counts as 0, and past the last
	// threshold the rank stays at the top (4).
	CHILLFARMGAME_API int32 Rank(int32 InReputation);

	// How much reputation is missing for the next rank, or 0 once the top rank is reached.
	CHILLFARMGAME_API int32 ToNext(int32 InReputation);
}
