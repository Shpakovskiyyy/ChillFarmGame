#include "TreeRegrowth.h"
#include "FarmCalendar.h"

namespace TreeRegrowth
{
	// Growing days a regrowing tree needs before it counts as grown.
	inline constexpr int32 GrownDays = 21;

	// Growing days a regrowing tree needs before it counts as young.
	inline constexpr int32 YoungDays = 10;

	// Growing days a regrowing tree needs before the stump becomes a sapling.
	inline constexpr int32 SaplingDays = 3;

	int32 CountGrowingDays(int32 InFelledDay, int32 InToday)
	{
		int32 Count = 0;
		for (int32 Day = InFelledDay + 1; Day <= InToday; ++Day)
			if (FarmCalendar::GetSeason(Day) != EFarmSeason::Winter) ++Count;
		return Count;
	}

	ETreeGrowth GetStage(int32 InGrowingDays)
	{
		if (InGrowingDays >= GrownDays) return ETreeGrowth::Grown;
		if (InGrowingDays >= YoungDays) return ETreeGrowth::Young;
		if (InGrowingDays >= SaplingDays) return ETreeGrowth::Sapling;
		return ETreeGrowth::Stump;
	}
}
