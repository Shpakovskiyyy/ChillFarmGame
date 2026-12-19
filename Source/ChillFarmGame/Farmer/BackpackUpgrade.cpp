#include "BackpackUpgrade.h"

namespace BackpackUpgrade
{
	int32 Slots(int32 InLevel)
	{
		const int32 Level = FMath::Clamp(InLevel, 0, MaxLevel);
		return BaseSlots + SlotsPerLevel * Level;
	}

	int32 Cost(int32 InLevel)
	{
		const int32 Level = FMath::Clamp(InLevel, 0, MaxLevel);
		if (Level >= MaxLevel) return 0;
		return BaseCost * (Level + 1) * (Level + 1);
	}
}
