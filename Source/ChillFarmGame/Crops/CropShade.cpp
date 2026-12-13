#include "CropShade.h"

namespace CropShade
{
	float GetSunlight(const FIntPoint& InTile, const TSet<FIntPoint>& InTallTiles, bool bInSelfTall)
	{
		// A tall crop reaches over its neighbours, so nothing dims it.
		if (bInSelfTall) return 1.f;

		int32 TallNeighbours = 0;
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				// The tile itself is not its own neighbour.
				if (DX == 0 && DY == 0) continue;
				if (InTallTiles.Contains(FIntPoint(InTile.X + DX, InTile.Y + DY))) ++TallNeighbours;
			}
		}

		const float Sunlight = 1.f - static_cast<float>(TallNeighbours) * ShadePerNeighbour;
		return FMath::Max(MinSunlight, Sunlight);
	}
}
