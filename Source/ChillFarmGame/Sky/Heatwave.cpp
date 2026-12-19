#include "Heatwave.h"

namespace Heatwave
{
	bool IsHeatwave(int32 InHotDays)
	{
		return InHotDays >= HeatwaveDayCount;
	}

	float WaterNeed(int32 InHotDays)
	{
		const int32 Clamped = FMath::Max(InHotDays, 0);
		// The first two hot days cost nothing extra; each day past the second adds NeedPerExtraHotDay.
		const int32 ExtraDays = FMath::Max(Clamped - 2, 0);
		return FMath::Min(1.f + ExtraDays * NeedPerExtraHotDay, MaxWaterNeed);
	}
}
