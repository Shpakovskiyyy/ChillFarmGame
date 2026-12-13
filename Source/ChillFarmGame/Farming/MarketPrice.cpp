#include "MarketPrice.h"

namespace MarketPrice
{
	int32 GetPrice(int32 InBasePrice, int32 InRecentlySold)
	{
		if (InBasePrice <= 0) return 0;

		const int32 Steps = FMath::Max(InRecentlySold, 0) / UnitsPerStep;
		const int32 Percent = FMath::Max(MinPercent, 100 - Steps * PercentOffPerStep);
		// Halves round up; a base above 0 never sells for less than 1.
		return FMath::Max(1, (InBasePrice * Percent + 50) / 100);
	}

	int32 Recover(int32 InRecentlySold, int32 InDays)
	{
		return FMath::Max(0, InRecentlySold - FMath::Max(InDays, 0) * UnitsPerStep);
	}
}
