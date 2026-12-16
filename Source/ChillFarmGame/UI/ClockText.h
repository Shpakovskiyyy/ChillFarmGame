#pragma once

#include "CoreMinimal.h"

// How the game clock reads. A pure rule: InHour is the fractional hour of the day, and the
// text is H:MM on a 24 hour clock. Nothing is saved, so the same hour always reads the same.
namespace ClockText
{
	// The clock text for a fractional hour: minutes step by 10, hours wrap modulo 24, and a
	// negative hour counts as 0. Format is H:MM, hours without a leading zero.
	CHILLFARMGAME_API FString Format(float InHour);
}
