#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// How much honey a beehive gains overnight. Pure rules over numbers: the hive keeps its own count,
// flowers are counted nearby, winter and rain stop the bees. Nothing is saved yet; a hive's honey
// is one number next to the tile it stands on.
namespace Beehive
{
	// The most honey a hive can hold before the keeper must harvest it.
	inline constexpr int32 Capacity = 10;

	// The honey in the hive the morning after a night: 0 gained in winter or after a wet day,
	// 1 otherwise, or 2 with 4 or more flowers nearby. Never above Capacity.
	CHILLFARMGAME_API int32 AfterNight(int32 InHoney, int32 InFlowers, EFarmSeason InSeason, bool bInWetDay);
}
