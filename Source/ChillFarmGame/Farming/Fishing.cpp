#include "Fishing.h"

namespace Fishing
{
	int32 GetBiteChancePercent(EFarmSeason InSeason, float InHour, bool bInRaining)
	{
		int32 Chance = BaseChancePercent;
		if (bInRaining) Chance += RainBonusPercent;
		if ((InHour >= 6.f && InHour < 9.f) || (InHour >= 18.f && InHour < 21.f)) Chance += GoodHoursBonusPercent;
		if (InSeason == EFarmSeason::Winter) Chance -= WinterPenaltyPercent;
		return FMath::Clamp(Chance, 0, 100);
	}
}
