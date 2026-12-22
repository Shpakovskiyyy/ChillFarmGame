#include "Bedtime.h"

namespace Bedtime
{
	// The latest bed hour that still earns the full night's stamina; later hours cost stamina.
	inline constexpr int32 FullStaminaLatestBedHour = 21;

	// The earliest bed hour in that same full-stamina band, HoursPerClock apart from the last.
	inline constexpr int32 FullStaminaEarliestBedHour = FullStaminaLatestBedHour - 3;

	// The last hour of the clock: a bed hour at or past it is the same night's late hours.
	inline constexpr int32 HoursPerClock = 24;

	// The stamina percent a full night of sleep restores.
	inline constexpr int32 FullStaminaPercent = 100;

	// The stamina percent of a bed hour in the first late band.
	inline constexpr int32 LateBedStaminaPercent = 90;

	// The stamina percent of a bed hour just after midnight.
	inline constexpr int32 VeryLateBedStaminaPercent = 75;

	// The stamina percent of any later bed hour: a short night always costs stamina.
	inline constexpr int32 ShortNightStaminaPercent = 50;

	int32 Stamina(int32 InBedHour)
	{
		if (InBedHour <= FullStaminaLatestBedHour && InBedHour >= FullStaminaEarliestBedHour) return FullStaminaPercent;
		if (InBedHour >= FullStaminaLatestBedHour + 1 && InBedHour < HoursPerClock) return LateBedStaminaPercent;
		if (InBedHour == 0 || InBedHour == 1) return VeryLateBedStaminaPercent;
		return ShortNightStaminaPercent;
	}
}
