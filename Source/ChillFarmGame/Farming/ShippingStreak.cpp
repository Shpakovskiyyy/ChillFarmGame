#include "ShippingStreak.h"

namespace ShippingStreak
{
	int32 BonusPercent(int32 InDays)
	{
		if (InDays <= 1) return 0;
		return FMath::Min((InDays - 1) * PercentPerStreakDay, MaxBonusPercent);
	}

	int32 Apply(int32 InValue, int32 InDays)
	{
		const auto Value = FMath::Max(InValue, 0);
		return Value + Value * BonusPercent(InDays) / 100;
	}
}
