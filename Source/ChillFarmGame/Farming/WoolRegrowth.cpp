#include "WoolRegrowth.h"

namespace WoolRegrowth
{
	float Fraction(int32 InDays, bool bFed)
	{
		const float Days = static_cast<float>(FMath::Max(InDays, 0));
		const float RegrowthDays = bFed ? DaysToFleeceFed : DaysToFleeceHungry;
		return FMath::Clamp(Days / RegrowthDays, 0.f, 1.f);
	}

	int32 Wool(int32 InDays, bool bFed)
	{
		if (Fraction(InDays, bFed) < 1.f) return 0;
		return bFed ? 2 : 1;
	}
}
