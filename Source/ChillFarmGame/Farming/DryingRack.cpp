#include "DryingRack.h"

namespace DryingRack
{
	int32 HoursNeeded(bool bRain)
	{
		return bRain ? RainHoursNeeded : ClearHoursNeeded;
	}

	bool IsDry(int32 InHours, bool bRain)
	{
		return FMath::Max(InHours, 0) >= HoursNeeded(bRain);
	}
}
