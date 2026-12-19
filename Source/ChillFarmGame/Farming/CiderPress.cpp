#include "CiderPress.h"

namespace CiderPress
{
	int32 Bottles(int32 InApples)
	{
		const int32 Clamped = FMath::Max(InApples, 0);
		return FMath::Min(Clamped / ApplesPerBottle, MaxBottles);
	}

	int32 ApplesLeft(int32 InApples)
	{
		const int32 Clamped = FMath::Max(InApples, 0);
		return Clamped - Bottles(InApples) * ApplesPerBottle;
	}
}
