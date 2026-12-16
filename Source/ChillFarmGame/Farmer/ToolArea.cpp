#include "ToolArea.h"

namespace ToolArea
{
	TArray<FIntPoint> Get(const FIntPoint& InTarget, const FIntPoint& InFacing, int32 InLevel)
	{
		const bool bHasFacing = InFacing == FIntPoint(1, 0) || InFacing == FIntPoint(-1, 0)
			|| InFacing == FIntPoint(0, 1) || InFacing == FIntPoint(0, -1);
		const int32 Level = FMath::Clamp(InLevel, 0, 3);

		if (!bHasFacing || Level == 0) return { InTarget };

		if (Level < 3)
		{
			const int32 Count = 1 + 2 * Level; // 3 tiles at level 1, 5 at level 2
			TArray<FIntPoint> Result;
			Result.Reserve(Count);
			for (int32 i = 0; i < Count; ++i) Result.Add(InTarget + InFacing * i);
			return Result;
		}

		const FIntPoint Side(-InFacing.Y, InFacing.X);
		TArray<FIntPoint> Result;
		Result.Reserve(9);
		for (int32 d = 0; d <= 2; ++d)
			for (int32 s = -1; s <= 1; ++s)
				Result.Add(InTarget + InFacing * d + Side * s);
		return Result;
	}
}
