#include "Forage.h"

namespace Forage
{
	namespace
	{
		// The base count per season, in season order: 0 spring, 1 summer, 2 autumn, 3 winter.
		constexpr int32 BaseCounts[] = { 6, 4, 8, 1 };

		// Extra items when it rained yesterday, on top of the season's base count.
		constexpr int32 RainBonus = 2;
	}

	int32 Count(int32 InSeason, bool bRainedYesterday)
	{
		if (InSeason < 0 || InSeason >= static_cast<int32>(UE_ARRAY_COUNT(BaseCounts))) return 0;
		return BaseCounts[InSeason] + (bRainedYesterday ? RainBonus : 0);
	}
}
