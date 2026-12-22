#include "ToolUpgrade.h"

namespace ToolUpgrade
{
	// The cost of each level a tool can buy, indexed by the level being bought from: levels 0 to
	// MaxLevel - 1, with nothing to buy at MaxLevel and beyond.
	inline constexpr int32 LevelCosts[] = { 500, 1500, 4000, 0 };

	// How many tiles one use of the tool works at each level, indexed the same way.
	inline constexpr int32 LevelTileCounts[] = { 1, 3, 5, 9 };

	int32 GetNextCost(int32 InLevel)
	{
		const int32 Level = FMath::Clamp(InLevel, 0, MaxLevel);
		return LevelCosts[Level];
	}

	int32 GetTileCount(int32 InLevel)
	{
		const int32 Level = FMath::Clamp(InLevel, 0, MaxLevel);
		return LevelTileCounts[Level];
	}
}
