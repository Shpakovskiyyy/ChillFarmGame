#include "CharityTier.h"

namespace CharityTier
{
	int32 Tier(int32 InTotalDonated)
	{
		const int32 Total = FMath::Max(InTotalDonated, 0);
		int32 Result = 0;
		for (const int32 Threshold : Thresholds)
		{
			if (Total >= Threshold) ++Result;
		}
		return Result;
	}
}
