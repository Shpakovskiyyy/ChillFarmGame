#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"

// How thick the morning fog is at a given clock hour. Like the weather, it depends only on the time
// of day, whether it rained yesterday and the season, so nothing is saved and a load gives the same
// result.
namespace MorningFog
{
	// The fog strength before any morning or season modifier, on its own already within 0..1.
	inline constexpr float BasePeak = 0.5f;

	// Added to the peak when it rained yesterday.
	inline constexpr float RainBonus = 0.3f;

	// Added to the peak in autumn.
	inline constexpr float AutumnBonus = 0.2f;

	// Subtracted from the peak in summer.
	inline constexpr float SummerPenalty = 0.3f;

	// The clock hour up to which the fog is at full peak strength.
	inline constexpr float PeakUntilHour = 7.f;

	// The clock hour from which there is no fog at all.
	inline constexpr float GoneHour = 10.f;

	// The fog strength at a clock hour, clamped to 0..1. Full peak until 7:00, a straight-line
	// fade to 0 at 10:00, and 0 after.
	CHILLFARMGAME_API float GetStrength(float InClockHour, bool bInRainedYesterday, EFarmSeason InSeason);
}
