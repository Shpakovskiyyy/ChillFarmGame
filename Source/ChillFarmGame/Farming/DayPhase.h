#pragma once

#include "CoreMinimal.h"

// The name of the day phase for a clock hour. Pure rule: the hour goes in, the name comes out.
// The hour wraps around 24, also for negative hours.
namespace DayPhase
{
	// The hour the day's phases begin: Morning 5..12, Afternoon 12..17, Evening 17..21, Night otherwise.
	CHILLFARMGAME_API FString Name(float InClockHour);
}
