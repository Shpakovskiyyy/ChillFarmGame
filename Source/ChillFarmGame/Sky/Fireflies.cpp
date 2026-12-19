#include "Fireflies.h"

namespace Fireflies
{
	float Amount(float InClockHour, EFarmSeason InSeason)
	{
		if (InSeason != EFarmSeason::Summer) return 0.f;
		if (InClockHour < RiseStartHour || InClockHour >= GoneHour) return 0.f;
		if (InClockHour < FullHour) return (InClockHour - RiseStartHour) / (FullHour - RiseStartHour);
		return 1.f;
	}
}
