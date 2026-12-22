#include "Fishing.h"

namespace Fishing
{
	// The clock hour the morning bite hours begin.
	constexpr float MorningBiteStartHour = 6.f;

	// The clock hour the morning bite hours end.
	constexpr float MorningBiteEndHour = 9.f;

	// The clock hour the evening bite hours begin.
	constexpr float EveningBiteStartHour = 18.f;

	// The clock hour the evening bite hours end.
	constexpr float EveningBiteEndHour = 21.f;

	int32 GetBiteChancePercent(EFarmSeason InSeason, float InHour, bool bInRaining)
	{
		int32 Chance = BaseChancePercent;
		if (bInRaining) Chance += RainBonusPercent;
		if ((InHour >= MorningBiteStartHour && InHour < MorningBiteEndHour) ||
			(InHour >= EveningBiteStartHour && InHour < EveningBiteEndHour)) Chance += GoodHoursBonusPercent;
		if (InSeason == EFarmSeason::Winter) Chance -= WinterPenaltyPercent;
		return FMath::Clamp(Chance, 0, 100);
	}
}
