#include "TreeRegrowth.h"
#include "FarmCalendar.h"

namespace TreeRegrowth
{
	int32 CountGrowingDays(int32 InFelledDay, int32 InToday)
	{
		int32 Count = 0;
		for (int32 Day = InFelledDay + 1; Day <= InToday; ++Day)
			if (FarmCalendar::GetSeason(Day) != EFarmSeason::Winter) ++Count;
		return Count;
	}

	ETreeGrowth GetStage(int32 InGrowingDays)
	{
		if (InGrowingDays >= 21) return ETreeGrowth::Grown;
		if (InGrowingDays >= 10) return ETreeGrowth::Young;
		if (InGrowingDays >= 3) return ETreeGrowth::Sapling;
		return ETreeGrowth::Stump;
	}
}
