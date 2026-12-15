#include "WateringCan.h"

namespace WateringCan
{
	int32 Capacity(int32 InTier)
	{
		switch (InTier)
		{
			case 1: return 20;
			case 2: return 40;
			case 3: return 70;
			default: return 0;
		}
	}

	int32 Pour(int32& InOutWater, int32 InTiles)
	{
		const int32 Poured = FMath::Min(InOutWater, FMath::Max(InTiles, 0));
		InOutWater -= Poured;
		return Poured;
	}

	int32 Refill(int32& InOutWater, int32 InTier)
	{
		const int32 Added = Capacity(InTier) - InOutWater;
		if (Added <= 0) return 0;
		InOutWater += Added;
		return Added;
	}
}
