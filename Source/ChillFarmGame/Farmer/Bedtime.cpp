#include "Bedtime.h"

namespace Bedtime
{
	int32 Stamina(int32 InBedHour)
	{
		if (InBedHour >= 18 && InBedHour <= 21) return 100;
		if (InBedHour == 22 || InBedHour == 23) return 90;
		if (InBedHour == 0 || InBedHour == 1) return 75;
		return 50;
	}
}
