#include "Daylight.h"

namespace Daylight
{
	float SunriseHour(EFarmSeason InSeason)
	{
		switch (InSeason)
		{
			case EFarmSeason::Summer: return 5.f;
			case EFarmSeason::Autumn: return 6.5f;
			case EFarmSeason::Winter: return 7.5f;
			default:                   return 6.f;
		}
	}

	float SunsetHour(EFarmSeason InSeason)
	{
		switch (InSeason)
		{
			case EFarmSeason::Summer: return 21.f;
			case EFarmSeason::Autumn: return 18.f;
			case EFarmSeason::Winter: return 16.5f;
			default:                   return 19.f;
		}
	}

	float DaylightHours(EFarmSeason InSeason)
	{
		return SunsetHour(InSeason) - SunriseHour(InSeason);
	}

	bool IsDaytime(float InClockHour, EFarmSeason InSeason)
	{
		const float Hour = FMath::Wrap(InClockHour, 0.f, 24.f);
		return Hour >= SunriseHour(InSeason) && Hour < SunsetHour(InSeason);
	}
}
