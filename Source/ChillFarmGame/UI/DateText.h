#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// The text shown for a day number, e.g. "Spring 1, Year 1". A pure reading of the calendar:
// it holds no state, so nothing new is saved and a load shows the same text.
namespace DateText
{
	// "Season DayOfSeason, Year N". A day below 1 counts as day 1.
	CHILLFARMGAME_API FString Format(int32 InDay);
}
