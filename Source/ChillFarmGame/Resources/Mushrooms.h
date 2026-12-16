#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// The chance mushrooms appear on a tile. Like the weather, it depends only on the season and the
// rain, so nothing is saved and a load gives the same result.
namespace Mushrooms
{
	// The chance every season except winter, per cent, without rain.
	inline constexpr int32 BaseChancePercent = 5;

	// The extra chance in autumn, where leaves and damp give mushrooms a home.
	inline constexpr int32 AutumnBonusPercent = 20;

	// The extra chance after a rainy night.
	inline constexpr int32 RainBonusPercent = 15;

	// The chance percent a tile has of growing a mushroom: 0 in winter, otherwise BaseChancePercent
	// plus AutumnBonusPercent in autumn and RainBonusPercent when it rained yesterday.
	CHILLFARMGAME_API int32 GetSpawnChancePercent(EFarmSeason InSeason, bool bInRainedYesterday);
}
