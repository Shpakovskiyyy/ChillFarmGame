#include "StormShelter.h"

namespace StormShelter
{
	bool IsProtected(const FIntPoint& InTile, TConstArrayView<FShelter> InShelters)
	{
		for (const FShelter& Shelter : InShelters)
		{
			// The square around the shelter. A distance is never below 0, so a negative radius matches nothing.
			if (FMath::Abs(InTile.X - Shelter.Tile.X) <= Shelter.Radius && FMath::Abs(InTile.Y - Shelter.Tile.Y) <= Shelter.Radius)
			{
				return true;
			}
		}
		return false;
	}
}
