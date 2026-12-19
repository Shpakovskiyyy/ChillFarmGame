#include "FarmerRules.h"

#include "FarmCalendar.h"


namespace FarmerRules
{
	namespace
	{
		float GetSecondsPerHour(float InDayLengthSeconds)
		{
			const auto Length = InDayLengthSeconds > 0.f ? InDayLengthSeconds : DefaultDayLengthSeconds;
			return Length / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
		}
	}

	float GetEnergyCost(float InBase, float InMultiplier)
	{
		if (InBase <= 0.f) return 0.f;
		return FMath::Max(1.f, FMath::FloorToFloat(InBase * InMultiplier + 0.5f));
	}

	float HoursToSeconds(float InHours, float InDayLengthSeconds)
	{
		return FMath::Max(0.f, InHours) * GetSecondsPerHour(InDayLengthSeconds);
	}

	float SecondsToHours(float InSeconds, float InDayLengthSeconds)
	{
		return FMath::Max(0.f, InSeconds) / GetSecondsPerHour(InDayLengthSeconds);
	}
}
