#include "SeasonEnd.h"

namespace SeasonEnd
{
	int32 DaysLeft(int32 InDay)
	{
		if (InDay < 1) return 0;
		return DaysPerSeason - 1 - ((InDay - 1) % DaysPerSeason);
	}

	bool CanFinish(int32 InDaysToGrow, int32 InDay)
	{
		return DaysLeft(InDay) >= FMath::Max(InDaysToGrow, 0);
	}
}
