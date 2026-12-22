#include "VillagePlan.h"

namespace VillagePlan
{
	FVillagePlanResult Plan(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres, int32 InSeed,
		TConstArrayView<FIntPoint> InFreeGround, TConstArrayView<FIntPoint> InReserved)
	{
		FVillagePlanResult Result;
		const TSet<FIntPoint> Resources(InFreeGround);
		TSet<FIntPoint> Occupied(InReserved);

		for (int32 Index = 0; Index < InCentres.Num(); ++Index)
		{
			auto Buildings = VillageLayout::Build(InGrid, InCentres[Index], InSeed + Index, Resources, Occupied);
			if (Buildings.IsEmpty()) continue;

			for (const auto& Building : Buildings)
			{
				for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
				{
					for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
					{
						const auto Tile = FIntPoint(X, Y);
						Occupied.Add(Tile);
						if (Resources.Contains(Tile)) Result.ResourcesToClear.Add(Tile);
					}
				}
			}

			FVillagePlan Village;
			Village.Centre = InCentres[Index];
			Village.Buildings = MoveTemp(Buildings);
			Result.Villages.Add(MoveTemp(Village));
		}

		return Result;
	}
}
