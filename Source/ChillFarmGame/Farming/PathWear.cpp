#include "PathWear.h"

namespace PathWear
{
	int32 AfterStep(int32 InWear)
	{
		return FMath::Clamp(InWear + StepWear, MinWear, MaxWear);
	}

	int32 AfterNight(int32 InWear)
	{
		return FMath::Clamp(InWear - NightWear, MinWear, MaxWear);
	}

	bool IsTrodden(int32 InWear)
	{
		return InWear >= TroddenThreshold;
	}
}
