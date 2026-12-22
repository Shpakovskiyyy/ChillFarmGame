#pragma once

#include "CoreMinimal.h"

// Where a chopped tree is in growing back. It is derived from the day number only, so nothing is
// saved: a load gives the same stage.
enum class ETreeGrowth : uint8
{
	// Too soon: the stump is still there and the tree has not started.
	Stump,
	Sapling,
	Young,
	Grown,
};

namespace TreeRegrowth
{
	// Growing days are the days d with InFelledDay < d <= InToday that are not winter: a chopped
	// tree grows on any day except the winter ones. InToday on or before InFelledDay counts 0.
	CHILLFARMGAME_API int32 CountGrowingDays(int32 InFelledDay, int32 InToday);

	// The stage for a number of growing days: the stage the stage thresholds in
	// TreeRegrowth's stage rule fall at or below InGrowingDays, Stump before the first one.
	CHILLFARMGAME_API ETreeGrowth GetStage(int32 InGrowingDays);
}
