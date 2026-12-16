#include "BuildingCost.h"

namespace BuildingCost
{
	namespace
	{
		// The gold and wood cost per tier, indexed by tier. Index 0 is unused: tiers start at 1.
		constexpr int32 GoldByTier[] = { -1, 1000, 3000, 10000 };
		constexpr int32 WoodByTier[] = { -1, 150, 300, 500 };

		bool IsKnownTier(int32 InTier)
		{
			return InTier >= 1 && InTier < static_cast<int32>(UE_ARRAY_COUNT(GoldByTier));
		}
	}

	int32 Gold(int32 InTier)
	{
		if (!IsKnownTier(InTier)) return -1;
		return GoldByTier[InTier];
	}

	int32 Wood(int32 InTier)
	{
		if (!IsKnownTier(InTier)) return -1;
		return WoodByTier[InTier];
	}

	bool CanAfford(int32 InTier, int32 InGold, int32 InWood)
	{
		const int32 Cost = Gold(InTier);
		if (Cost < 0) return false;
		return InGold >= Cost && InWood >= Wood(InTier);
	}
}
