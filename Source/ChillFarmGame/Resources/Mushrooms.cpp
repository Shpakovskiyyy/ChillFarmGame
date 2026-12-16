#include "Mushrooms.h"

namespace Mushrooms
{
	int32 GetSpawnChancePercent(EFarmSeason InSeason, bool bInRainedYesterday)
	{
		if (InSeason == EFarmSeason::Winter) return 0;
		int32 Chance = BaseChancePercent;
		if (InSeason == EFarmSeason::Autumn) Chance += AutumnBonusPercent;
		if (bInRainedYesterday) Chance += RainBonusPercent;
		return Chance;
	}
}
