#include "SapTap.h"

namespace SapTap
{
	int32 Litres(int32 InDays, int32 InTrees)
	{
		const int32 Days = FMath::Max(0, InDays);
		const int32 Trees = FMath::Max(0, InTrees);
		const int32 Collected = Trees * (Days / DaysPerLitre);
		return FMath::Min(Collected, TankCapacity);
	}
}
