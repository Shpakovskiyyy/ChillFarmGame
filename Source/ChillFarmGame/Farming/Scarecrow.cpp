#include "Scarecrow.h"

namespace Scarecrow
{
	bool IsCovered(const FIntPoint& InTile, TConstArrayView<FIntPoint> InScarecrows)
	{
		for (const auto& ScarecrowTile : InScarecrows)
		{
			const int32 DX = InTile.X - ScarecrowTile.X;
			const int32 DY = InTile.Y - ScarecrowTile.Y;
			if (DX * DX + DY * DY <= Radius * Radius) return true;
		}
		return false;
	}

	int32 GetBirdChancePercent(EFarmSeason InSeason, bool bInCovered)
	{
		if (bInCovered || InSeason == EFarmSeason::Winter) return 0;
		return BaseBirdChancePercent;
	}
}
