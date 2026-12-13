#include "RoadWidth.h"

namespace RoadWidth
{
	TSet<FIntPoint> Widen(TConstArrayView<FIntPoint> InPath, int32 InWidth, const FIntPoint& InGridSize)
	{
		const int32 Width = FMath::Clamp(InWidth, 1, 3);
		// How far the square reaches below the path tile. Only the widest road also grows backwards.
		const int32 Low = Width >= 3 ? -1 : 0;
		const int32 High = Width >= 3 ? 1 : Width - 1;

		TSet<FIntPoint> Covered;
		for (const FIntPoint& PathTile : InPath)
			for (int32 Y = Low; Y <= High; ++Y)
				for (int32 X = Low; X <= High; ++X)
				{
					const auto Tile = PathTile + FIntPoint(X, Y);
					if (Tile.X >= 0 && Tile.Y >= 0 && Tile.X < InGridSize.X && Tile.Y < InGridSize.Y) Covered.Add(Tile);
				}
		return Covered;
	}
}
