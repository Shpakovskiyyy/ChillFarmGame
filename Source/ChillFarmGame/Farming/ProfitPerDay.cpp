#include "ProfitPerDay.h"

namespace ProfitPerDay
{
	float Get(int32 InSellPrice, int32 InSeedCost, int32 InGrowDays)
	{
		const float Days = static_cast<float>(FMath::Max(InGrowDays, 1));
		return (static_cast<float>(InSellPrice) - static_cast<float>(InSeedCost)) / Days;
	}
}
