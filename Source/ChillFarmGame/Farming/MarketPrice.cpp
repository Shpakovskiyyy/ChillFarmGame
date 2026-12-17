#include "MarketPrice.h"
#include "Wallet.h"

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

	int32 GetBatchValue(int32 InBasePrice, int32 InRecentlySold, int32 InCount)
	{
		if (InBasePrice <= 0 || InCount <= 0) return 0;

		const int32 Sold = FMath::Max(InRecentlySold, 0);
		// int64 so a huge batch cannot overflow an int32 before the clamp.
		int64 Sum = 0;
		for (int32 i = 0; i < InCount; ++i)
		{
			Sum += GetPrice(InBasePrice, Sold + i);
		}
		return static_cast<int32>(FMath::Min<int64>(Sum, FWallet::GoldCap));
	}

	int32 Recover(int32 InRecentlySold, int32 InDays)
	{
		return FMath::Max(0, InRecentlySold - FMath::Max(InDays, 0) * UnitsPerStep);
	}
}
