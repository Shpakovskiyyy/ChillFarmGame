#include "Trellis.h"

namespace Trellis
{
	int32 Harvests(int32 InDaysPlanted, int32 InMatureDays, int32 InRegrowDays)
	{
		const int32 DaysPlanted = FMath::Max(0, InDaysPlanted);
		const int32 MatureDays = FMath::Max(0, InMatureDays);
		const int32 RegrowDays = FMath::Max(0, InRegrowDays);

		if (DaysPlanted < MatureDays) return 0;
		if (RegrowDays < 1) return 1;
		return 1 + (DaysPlanted - MatureDays) / RegrowDays;
	}
}
