#include "VillagePlan.h"

#include "TownLayout.h"

namespace VillagePlan
{
	FVillagePlan FromTown(const FTownPlan& InTown)
	{
		FVillagePlan Village;
		Village.Centre = InTown.Centre;
		Village.Buildings.Reserve(InTown.Buildings.Num());
		for (const auto& Building : InTown.Buildings) Village.Buildings.Add(Building.AsVillageBuilding());
		for (const auto* Tiles : { &InTown.StreetTiles, &InTown.SquareTiles, &InTown.GreenTiles, &InTown.PathTiles }) Village.OpenGround.Append(*Tiles);
		Village.Gardens = InTown.GardenTiles;
		Village.Fences = InTown.FenceTiles;
		Village.Tree = InTown.Green;
		return Village;
	}

	FVillagePlanResult Plan(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres, int32 InSeed,
		TConstArrayView<FIntPoint> InFreeGround, TConstArrayView<FIntPoint> InReserved, const FTownPlan* InTown)
	{
		FVillagePlanResult Result;
		const TSet<FIntPoint> Resources(InFreeGround);
		TSet<FIntPoint> Occupied(InReserved);

		const auto Take = [&Resources, &Occupied, &Result](const FIntPoint& InTile)
		{
			Occupied.Add(InTile);
			if (Resources.Contains(InTile)) Result.ResourcesToClear.Add(InTile);
		};
		const auto TakeFootprints = [&Take](TConstArrayView<FVillageBuilding> InBuildings)
		{
			for (const auto& Building : InBuildings)
			{
				for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
				{
					for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X) Take(FIntPoint(X, Y));
				}
			}
		};

		if (InTown && !InTown->IsEmpty())
		{
			const auto& Town = Result.Villages.Add_GetRef(FromTown(*InTown));
			TakeFootprints(Town.Buildings);
			for (const auto* Tiles : { &Town.OpenGround, &Town.Gardens, &Town.Fences })
			{
				for (const auto& Tile : *Tiles) Take(Tile);
			}
		}

		for (int32 Index = 0; Index < InCentres.Num(); ++Index)
		{
			auto Buildings = VillageLayout::Build(InGrid, InCentres[Index], InSeed + Index, Resources, Occupied);
			if (Buildings.IsEmpty()) continue;

			TakeFootprints(Buildings);

			FVillagePlan Village;
			Village.Centre = InCentres[Index];
			Village.Buildings = MoveTemp(Buildings);
			Result.Villages.Add(MoveTemp(Village));
		}

		return Result;
	}
}
