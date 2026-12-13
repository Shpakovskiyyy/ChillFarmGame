#include "HarvestQuality.h"

namespace HarvestQuality
{
	EHarvestQuality Get(int32 InHealth, bool bInOverripe)
	{
		EHarvestQuality Quality = EHarvestQuality::Normal;
		if (InHealth < PoorHealth) Quality = EHarvestQuality::Poor;
		else if (InHealth >= GoodHealth) Quality = EHarvestQuality::Good;

		// Overripe drops one step; Poor is already the lowest.
		if (bInOverripe && Quality != EHarvestQuality::Poor)
		{
			Quality = Quality == EHarvestQuality::Good ? EHarvestQuality::Normal : EHarvestQuality::Poor;
		}
		return Quality;
	}

	int32 GetPrice(int32 InBasePrice, EHarvestQuality InQuality)
	{
		if (InBasePrice <= 0) return 0;

		int32 Percent = 100;
		if (InQuality == EHarvestQuality::Poor) Percent = 75;
		else if (InQuality == EHarvestQuality::Good) Percent = 125;

		return FMath::Max(1, (InBasePrice * Percent + 50) / 100);
	}
}
