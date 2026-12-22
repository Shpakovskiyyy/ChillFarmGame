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

	// Flowers nearby that earn the bigger overnight gain.
	inline constexpr int32 BigGainFlowers = 4;

	// Honey gained overnight when BigGainFlowers flowers are nearby, instead of one.
	inline constexpr int32 BigGain = 2;

	// The honey in the hive the morning after a night: 0 gained in winter or after a wet day,
	// 1 otherwise, or BigGain with BigGainFlowers flowers nearby. Never above Capacity.
	CHILLFARMGAME_API int32 AfterNight(int32 InHoney, int32 InFlowers, EFarmSeason InSeason, bool bInWetDay);
}
