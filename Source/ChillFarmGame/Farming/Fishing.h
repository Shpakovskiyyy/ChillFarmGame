#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"

// The chance a cast leads to a bite. A pure rule over the season, the hour and the rain, so nothing
// is saved and a load gives the same chance.
namespace Fishing
{
	// The bite chance percent at the start: what the player faces before any modifier applies.
	inline constexpr int32 BaseChancePercent = 30;

	// Extra chance percent while it rains.
	inline constexpr int32 RainBonusPercent = 20;

	// Extra chance percent in the morning and evening bite hours, MorningBiteStartHour..MorningBiteEndHour
	// and EveningBiteStartHour..EveningBiteEndHour, start included and end excluded (the hour
	// constants live in Fishing.cpp).
	inline constexpr int32 GoodHoursBonusPercent = 15;

	// Chance percent taken away in winter: the fish are less active.
	inline constexpr int32 WinterPenaltyPercent = 10;

	// The bite chance percent: BaseChancePercent, plus RainBonusPercent in the rain and
	// GoodHoursBonusPercent in the bite hours, minus WinterPenaltyPercent in winter, clamped to
	// 0..100.
	CHILLFARMGAME_API int32 GetBiteChancePercent(EFarmSeason InSeason, float InHour, bool bInRaining);
}
