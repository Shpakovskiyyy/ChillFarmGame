#include "WateringCan.h"

namespace WateringCan
{
	// The capacity of each can tier: 0 is no can, then one entry per tier up to the top one.
	inline constexpr int32 TierCapacities[] = { 0, 20, 40, 70 };

	int32 Capacity(int32 InTier)
	{
		if (InTier < 0 || InTier >= static_cast<int32>(UE_ARRAY_COUNT(TierCapacities))) return 0;
		return TierCapacities[InTier];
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
