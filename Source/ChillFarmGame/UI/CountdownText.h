#pragma once

#include "CoreMinimal.h"

// A pure rule for wording how far away a day count is: below 0 "Past", 0 "Today", 1 "Tomorrow",
// 2 to 13 "In N days", 14 and more "In N weeks" with N = days / 7 rounded down.
namespace CountdownText
{
	CHILLFARMGAME_API FString Make(int32 InDaysUntil);
}
