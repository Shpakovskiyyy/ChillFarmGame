#include "Perennials.h"

namespace Perennials
{
	bool IsMature(int32 InAgeDays, const FPerennialDef& InDef)
	{
		return InAgeDays >= InDef.DaysToMature;
	}

	int32 AfterNight(int32 InFruit, int32 InAgeDays, int32 InDayOfSeason, EFarmSeason InSeason, const FPerennialDef& InDef)
	{
		if (InSeason != InDef.FruitSeason) return 0;
		if (!IsMature(InAgeDays, InDef)) return 0;

		const int32 Period = FMath::Max(1, InDef.DaysPerFruit);
		if (InDayOfSeason % Period != 0) return InFruit;

		return FMath::Min(InFruit + 1, InDef.MaxFruit);
	}
}
