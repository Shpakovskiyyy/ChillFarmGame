#include "ShadowLength.h"

namespace ShadowLength
{
	// The clock hour the sun comes up: shadows are longest in the morning up to here.
	constexpr float SunriseHour = 6.f;

	// The clock hour the sun goes down: shadows are longest in the evening from here.
	constexpr float SunsetHour = 18.f;

	// Midpoint of daylight.
	constexpr float NoonHour = (SunriseHour + SunsetHour) / 2.f;

	// Hours from noon to either end of daylight.
	constexpr float HalfDaylightHours = SunsetHour - NoonHour;

	// The shadow multiplier at noon, the shortest of the day.
	constexpr float NoonMultiplier = 0.5f;

	// How much the shadow multiplier grows over the hours from noon to the edge of the day.
	constexpr float DayRangeMultiplier = 2.5f;

	// The shadow multiplier outside the daylight hours, the longest of the day.
	constexpr float NightMultiplier = 3.f;

	float Multiplier(float InClockHour)
	{
		if (InClockHour < SunriseHour || InClockHour > SunsetHour) return NightMultiplier;

		const auto FromNoon = FMath::Abs(InClockHour - NoonHour) / HalfDaylightHours;
		return NoonMultiplier + DayRangeMultiplier * FromNoon;
	}
}
