#pragma once

#include "CoreMinimal.h"

// How much forage spawns in a day. Like the weather and storm damage, it is decided by the season
// and whether it rained yesterday only, so nothing is saved and a load gives the same result.
namespace Forage
{
	// The number of forage items that spawn today: a base count per season plus a bonus when it
	// rained yesterday. Any season number other than 0..3 gives 0.
	CHILLFARMGAME_API int32 Count(int32 InSeason, bool bRainedYesterday);
}
