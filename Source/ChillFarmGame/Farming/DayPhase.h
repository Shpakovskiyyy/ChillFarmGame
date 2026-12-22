#pragma once

#include "CoreMinimal.h"

// The name of the day phase for a clock hour. Pure rule: the hour goes in, the name comes out.
// The hour wraps around 24, also for negative hours.
namespace DayPhase
{
	// The clock hour the Morning phase begins.
	inline constexpr float MorningStartHour = 5.f;

	// The clock hour the Afternoon phase begins.
	inline constexpr float AfternoonStartHour = 12.f;

	// The clock hour the Evening phase begins.
	inline constexpr float EveningStartHour = 17.f;

	// The clock hour the Night phase begins.
	inline constexpr float NightStartHour = 21.f;

	// The hour the day's phases begin: Morning from MorningStartHour, Afternoon from
	// AfternoonStartHour, Evening from EveningStartHour, Night from NightStartHour.
	CHILLFARMGAME_API FString Name(float InClockHour);
}
