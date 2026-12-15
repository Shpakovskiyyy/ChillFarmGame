#include "Sprinklers.h"

namespace Sprinklers
{
	TArray<FIntPoint> GetCovered(FIntPoint InCentre, int32 InTier, FIntPoint InGridSize)
	{
		TArray<FIntPoint> Covered;

		int32 Radius;
		bool bOrthogonalOnly;
		switch (InTier)
		{
			case 1: Radius = 1; bOrthogonalOnly = true;  break;
			case 2: Radius = 1; bOrthogonalOnly = false; break;
			case 3: Radius = 2; bOrthogonalOnly = false; break;
			default: return Covered;
		}

		// Walking Y then X leaves the result sorted by Y, then X, with no sort at all.
		for (int32 Y = FMath::Max(0, InCentre.Y - Radius); Y <= FMath::Min(InGridSize.Y - 1, InCentre.Y + Radius); ++Y)
		{
			for (int32 X = FMath::Max(0, InCentre.X - Radius); X <= FMath::Min(InGridSize.X - 1, InCentre.X + Radius); ++X)
			{
				const auto Offset = FIntPoint(X - InCentre.X, Y - InCentre.Y);
				if (Offset.X == 0 && Offset.Y == 0) continue;

				const int32 Distance = bOrthogonalOnly ? FMath::Abs(Offset.X) + FMath::Abs(Offset.Y) : FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y));
				if (Distance > Radius) continue;

				Covered.Add(Offset + InCentre);
			}
		}

		return Covered;
	}
}
