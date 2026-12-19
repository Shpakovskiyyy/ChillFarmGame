#pragma once

#include "CoreMinimal.h"

// Phrasing for how long ago something happened, in whole days.
// Boundaries: 0 and negative days are "today", 1 is "yesterday", under 7 days are
// counted in days, under 28 in whole weeks, otherwise "long ago".
namespace TimeAgoText
{
	CHILLFARMGAME_API FString Format(int32 InDays);
}
