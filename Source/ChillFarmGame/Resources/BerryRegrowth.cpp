#include "BerryRegrowth.h"

namespace BerryRegrowth
{
	int32 Berries(int32 InDaysSincePick)
	{
		const int32 Days = FMath::Max(0, InDaysSincePick);
		const int32 Raw = (Days - 1) * BerriesPerDay;
		return FMath::Clamp(Raw, 0, MaxBerries);
	}

	bool IsBare(int32 InDaysSincePick)
	{
		return Berries(InDaysSincePick) == 0;
	}
}
