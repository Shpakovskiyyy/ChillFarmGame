#include "Beehive.h"

namespace Beehive
{
	int32 AfterNight(int32 InHoney, int32 InFlowers, EFarmSeason InSeason, bool bInWetDay)
	{
		int32 Gained = 0;
		if (InSeason != EFarmSeason::Winter && !bInWetDay)
		{
			Gained = InFlowers >= BigGainFlowers ? BigGain : 1;
		}
		return FMath::Min(InHoney + Gained, Capacity);
	}
}
