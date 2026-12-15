#include "Incubator.h"

namespace Incubator
{
	int32 DaysToHatch(EIncubatorEgg InEgg)
	{
		return HatchDays[static_cast<uint8>(InEgg)];
	}

	int32 DaysLeft(EIncubatorEgg InEgg, int32 InDayPlaced, int32 InToday)
	{
		// A today before the day placed never happened; the egg waits from its day placed.
		const int32 EffectiveToday = FMath::Max(InToday, InDayPlaced);
		return FMath::Max(DaysToHatch(InEgg) - (EffectiveToday - InDayPlaced), 0);
	}

	bool IsReady(EIncubatorEgg InEgg, int32 InDayPlaced, int32 InToday)
	{
		return DaysLeft(InEgg, InDayPlaced, InToday) == 0;
	}
}
