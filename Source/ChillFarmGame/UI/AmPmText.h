#pragma once

#include "CoreMinimal.h"

// Twelve hour clock text. A pure rule: the hour wraps around 24 and the minutes are
// clamped to 0..59, so any input gives a readable string.
namespace AmPmText
{
	// "12:05 AM" style: twelve hour clock, AM or PM, two digit minutes, no leading
	// zero on the hour.
	CHILLFARMGAME_API FString Format(int32 InHour, int32 InMinute);
}
