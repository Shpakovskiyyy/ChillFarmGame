#pragma once

#include "CoreMinimal.h"

// Festival days: like the weather, they are decided by the day number alone, so nothing is saved
// and a load gives the same festival. The rule is pure: it looks at the day and says what it is.
namespace Festivals
{
	// The name of the festival on InDay, empty on other days. A day below 1 counts as day 1.
	CHILLFARMGAME_API FString GetName(int32 InDay);

	// How many days until the next festival: 0 on a festival day, counting the wrap of the year
	// (day 109 "Snow Feast" is 15 days from day 110). A day below 1 counts as day 1.
	CHILLFARMGAME_API int32 GetDaysUntilNext(int32 InDay);
}
