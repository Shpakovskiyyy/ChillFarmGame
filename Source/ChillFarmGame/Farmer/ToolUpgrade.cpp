#include "ToolUpgrade.h"

namespace ToolUpgrade
{
	int32 GetNextCost(int32 InLevel)
	{
		const int32 Level = FMath::Clamp(InLevel, 0, MaxLevel);
		switch (Level)
		{
		case 0: return 500;
		case 1: return 1500;
		case 2: return 4000;
		default: return 0;
		}
	}

	int32 GetTileCount(int32 InLevel)
	{
		const int32 Level = FMath::Clamp(InLevel, 0, MaxLevel);
		switch (Level)
		{
		case 0: return 1;
		case 1: return 3;
		case 2: return 5;
		default: return 9;
		}
	}
}
