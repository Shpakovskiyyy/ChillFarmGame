// Specs for the town layout rule (D110): what it builds, where it may not, and that every door can be walked to.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileReachability.h"
#include "TownLayout.h"
#include "TownTestMaps.h"
#include "VillageLayout.h"
#include "VillagerPosts.h"

using namespace TileTestUtils;

namespace TownLayoutSpecPrivate
{
	constexpr int32 MapSide = 160;
	constexpr int32 Seeds = 6;
	const FIntPoint TownCentre(80, 80);
	const FIntPoint TownFarm(14, 70);

	FTileGrid MakeTownMeadow()
	{
		FTileGrid Grid(MakeLayout(MapSide, MapSide));
		for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
		{
			Grid.ApplyMutation(Grid.GetLayout().ToTile(Index),
				FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains).SetHeight(2));
		}
		return Grid;
	}

	void Fill(FTileGrid& OutGrid, const FIntPoint& InFrom, const FIntPoint& InTo, const FTileMutation& InMutation)
	{
		for (int32 Y = InFrom.Y; Y <= InTo.Y; ++Y)
		{
			for (int32 X = InFrom.X; X <= InTo.X; ++X) OutGrid.ApplyMutation(FIntPoint(X, Y), InMutation);
		}
	}

	FTownInput MakeInput(int32 InSeed)
	{
		FTownInput Input;
		Input.Centre = TownCentre;
		Input.Farm = TownFarm;
		Input.Seed = InSeed;
		return Input;
	}

	bool IsWalled(const FTownBuilding& InBuilding)
	{
		return InBuilding.Kind != ETownBuildingKind::Well && InBuilding.Kind != ETownBuildingKind::Noticeboard;
	}

	// Every tile a character can walk to from InStart with the buildings and fences standing.
	TSet<FIntPoint> WalkFrom(const FTileGrid& InGrid, const FTownPlan& InPlan, const FIntPoint& InStart)
	{
		TSet<FIntPoint> Blocked(InPlan.FenceTiles);
		for (const auto& Building : InPlan.Buildings)
		{
			for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
			{
				for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X) Blocked.Add(FIntPoint(X, Y));
			}
		}
		TSet<FIntPoint> Seen = { InStart };
		TArray<FIntPoint> Queue = { InStart };
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Queue[Head];
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				const auto* Data = InGrid.FindTile(Next);
				if (!Data || Seen.Contains(Next) || Blocked.Contains(Next)) continue;
				if (!TileReachability::CanStep(InGrid.GetTile(Tile), *Data, Offset)) continue;
				Seen.Add(Next);
				Queue.Add(Next);
			}
		}
		return Seen;
	}

	// The promises every plan keeps, whatever the land. Says in OutWhy which one broke.
	bool CheckPlan(const FTileGrid& InGrid, const FTownPlan& InPlan, const FTownInput& InInput, FString& OutWhy)
	{
		TMap<FIntPoint, FString> Taken;
		const auto Take = [&](const FIntPoint& InTile, const FString& InBy)
		{
			const auto* Data = InGrid.FindTile(InTile);
			if (!Data || Data->IsWater()) OutWhy = FString::Printf(TEXT("%s on water or off the map at %s"), *InBy, *ToTestString(InTile));
			if (InInput.Kept.Contains(InTile)) OutWhy = FString::Printf(TEXT("%s on kept land at %s"), *InBy, *ToTestString(InTile));
			if (const auto* Other = Taken.Find(InTile))
			{
				OutWhy = FString::Printf(TEXT("%s and %s share %s"), *InBy, **Other, *ToTestString(InTile));
			}
			Taken.Add(InTile, InBy);
		};
		for (const auto& Building : InPlan.Buildings)
		{
			const auto* First = InGrid.FindTile(Building.NW);
			for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
			{
				for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X)
				{
					const auto Tile = FIntPoint(X, Y);
					Take(Tile, TEXT("a building"));
					const auto* Data = InGrid.FindTile(Tile);
					if (!Data || !First) continue;
					if (Data->IsSlope() || Data->Height != First->Height) OutWhy = TEXT("a building on uneven ground at ") + ToTestString(Tile);
					if (Data->Type == ETileType::Road) OutWhy = TEXT("a building on the road at ") + ToTestString(Tile);
					if (Data->HasFlag(ETileFlags::Occupied) && !InInput.FreeGround.Contains(Tile))
					{
						OutWhy = TEXT("a building over something standing at ") + ToTestString(Tile);
					}
				}
			}
		}
		for (const auto& Tile : InPlan.StreetTiles) Take(Tile, TEXT("street"));
		for (const auto& Tile : InPlan.SquareTiles) if (!Taken.Contains(Tile)) Take(Tile, TEXT("square"));
		for (const auto& Tile : InPlan.GreenTiles) Take(Tile, TEXT("green"));
		for (const auto& Tile : InPlan.PathTiles) Take(Tile, TEXT("path"));
		for (const auto& Tile : InPlan.GardenTiles) Take(Tile, TEXT("garden"));
		for (const auto& Tile : InPlan.FenceTiles) Take(Tile, TEXT("fence"));

		for (const auto& Street : InPlan.Streets)
		{
			for (int32 At = 1; At < Street.Path.Num(); ++At)
			{
				const auto Offset = Street.Path[At] - Street.Path[At - 1];
				if (FMath::Abs(Offset.X) + FMath::Abs(Offset.Y) != 1
					|| !TileReachability::CanStep(InGrid.GetTile(Street.Path[At - 1]), InGrid.GetTile(Street.Path[At]), Offset))
				{
					OutWhy = TEXT("a street that cannot be walked at ") + ToTestString(Street.Path[At]);
				}
			}
		}

		if (const int32 Streetless = TownTestMaps::CountStreetless(InGrid, InPlan))
		{
			OutWhy = FString::Printf(TEXT("%d buildings with no street in front"), Streetless);
		}
		const auto Walked = InPlan.IsEmpty() ? TSet<FIntPoint>() : WalkFrom(InGrid, InPlan, InPlan.Entry);
		for (const auto& Building : InPlan.Buildings)
		{
			if (!Walked.Contains(Building.Door))
			{
				OutWhy = FString::Printf(TEXT("the door of kind %d at %s cannot be walked to"),
					static_cast<int32>(Building.Kind), *ToTestString(Building.Door));
			}
			if (!IsWalled(Building)) continue;
			FVillageBuilding Same;
			Same.NW = Building.NW;
			Same.Size = Building.Size;
			Same.Facing = Building.Facing;
			if (VillagePosts::GetDoorTile(Same) != Building.Door) OutWhy = TEXT("a door not in front of its building at ") + ToTestString(Building.Door);
		}
		// No two buildings touch: there is a way between any two.
		for (const auto& First : InPlan.Buildings)
		{
			for (const auto& Second : InPlan.Buildings)
			{
				if (&First == &Second) continue;
				if (First.NW.X <= Second.GetMax().X + 1 && Second.NW.X <= First.GetMax().X + 1
					&& First.NW.Y <= Second.GetMax().Y + 1 && Second.NW.Y <= First.GetMax().Y + 1)
				{
					OutWhy = TEXT("two buildings touching at ") + ToTestString(First.NW);
				}
			}
		}
		return OutWhy.IsEmpty();
	}

	bool HasKind(const FTownPlan& InPlan, ETownBuildingKind InKind)
	{
		return InPlan.Buildings.ContainsByPredicate([InKind](const FTownBuilding& InBuilding) { return InBuilding.Kind == InKind; });
	}

	bool IsSame(const FTownPlan& A, const FTownPlan& B)
	{
		if (A.Buildings.Num() != B.Buildings.Num() || A.Centre != B.Centre || A.Green != B.Green) return false;
		for (int32 At = 0; At < A.Buildings.Num(); ++At)
		{
			const auto& First = A.Buildings[At];
			const auto& Second = B.Buildings[At];
			if (First.Kind != Second.Kind || First.NW != Second.NW || First.Facing != Second.Facing || First.Variant != Second.Variant)
			{
				return false;
			}
		}
		return A.StreetTiles == B.StreetTiles && A.GardenTiles == B.GardenTiles && A.FenceTiles == B.FenceTiles;
	}
}


BEGIN_DEFINE_SPEC(FTownLayoutSpec, "ChillFarmGame.World.TownLayout", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTownLayoutSpec)

void FTownLayoutSpec::Define()
{
	using namespace TownLayoutSpecPrivate;

	Describe("The shopping list", [this]()
	{
		It("is as long as asked and starts with the shops the villagers work in", [this]()
		{
			const auto List = TownLayout::MakeShoppingList(50);
			TestEq(*this, TEXT("Length"), List.Num(), 50);
			for (const auto Kind : { ETownBuildingKind::GeneralStore, ETownBuildingKind::SeedStall, ETownBuildingKind::Smithy,
				ETownBuildingKind::FeedStore, ETownBuildingKind::House })
			{
				TestTrue(TEXT("Among the first five"), TownLayout::MakeShoppingList(5).Contains(Kind));
			}
			TestEq(*this, TEXT("Nothing asked"), TownLayout::MakeShoppingList(0).Num(), 0);
		});
	});

	Describe("Open land", [this]()
	{
		It("gets the buildings asked for, with a square, a well, a noticeboard and a green", [this]()
		{
			const auto Grid = MakeTownMeadow();
			for (int32 Seed = 1; Seed <= Seeds; ++Seed)
			{
				const auto Input = MakeInput(Seed);
				const auto Plan = TownLayout::Build(Grid, Input, {});
				TestEq(*this, TEXT("Buildings"), Plan.CountBuildings(), 48);
				TestTrue(TEXT("Well"), HasKind(Plan, ETownBuildingKind::Well));
				TestTrue(TEXT("Noticeboard"), HasKind(Plan, ETownBuildingKind::Noticeboard));
				TestTrue(TEXT("Square"), Plan.SquareTiles.Num() > 50);
				TestTrue(TEXT("Green"), Plan.Green != FIntPoint::NoneValue);
				TestTrue(TEXT("Side streets"), Plan.Streets.Num() > 3);
				TestTrue(TEXT("Gardens"), !Plan.GardenTiles.IsEmpty());
				TestTrue(TEXT("Fences"), !Plan.FenceTiles.IsEmpty());
				FString Why;
				TestTrue(TEXT("Keeps its promises"), CheckPlan(Grid, Plan, Input, Why));
				if (!Why.IsEmpty()) AddError(FString::Printf(TEXT("seed %d: %s"), Seed, *Why));
			}
		});

		It("builds houses bigger where there is room, without moving a door or losing a building", [this]()
		{
			const auto Grid = MakeTownMeadow();
			FTownSettings Small;
			Small.MaxHouseSide = Small.MinHouseSide;
			TSet<int32> Sides;
			for (int32 Seed = 1; Seed <= Seeds; ++Seed)
			{
				const auto Input = MakeInput(Seed);
				const auto Least = TownLayout::Build(Grid, Input, Small);
				const auto Mixed = TownLayout::Build(Grid, Input, {});
				TestTrue(TEXT("The same streets"), Mixed.StreetTiles == Least.StreetTiles);
				if (!TestTrue(TEXT("The same buildings"), Mixed.Buildings.Num() == Least.Buildings.Num())) continue;
				for (int32 At = 0; At < Mixed.Buildings.Num(); ++At)
				{
					const auto& Building = Mixed.Buildings[At];
					TestTrue(TEXT("The same door"), Building.Door == Least.Buildings[At].Door);
					if (Building.Kind != ETownBuildingKind::House) continue;
					TestTrue(TEXT("Square"), Building.Size.X == Building.Size.Y);
					TestTrue(TEXT("The smallest without room to grow"), Least.Buildings[At].Size.X == Small.MinHouseSide);
					Sides.Add(Building.Size.X);
				}
			}
			TestTrue(TEXT("Three sizes"), Sides.Num() == 3 && Sides.Contains(6) && Sides.Contains(7) && Sides.Contains(8));
		});

		It("builds as many as the setting says", [this]()
		{
			const auto Grid = MakeTownMeadow();
			for (const int32 Count : { 8, 20, 40, 60 })
			{
				FTownSettings Settings;
				Settings.BuildingCount = Count;
				const auto Plan = TownLayout::Build(Grid, MakeInput(3), Settings);
				TestEq(*this, *FString::Printf(TEXT("Asked for %d"), Count), Plan.CountBuildings(), Count);
			}
		});

		It("gives the same town for the same map and seed, and another for another seed", [this]()
		{
			const auto Grid = MakeTownMeadow();
			const auto First = TownLayout::Build(Grid, MakeInput(7), {});
			TestTrue(TEXT("Same"), IsSame(First, TownLayout::Build(Grid, MakeInput(7), {})));
			TestFalse(TEXT("Another seed"), IsSame(First, TownLayout::Build(Grid, MakeInput(8), {})));
		});

		It("starts its main street on the farm's side", [this]()
		{
			const auto Grid = MakeTownMeadow();
			const auto Plan = TownLayout::Build(Grid, MakeInput(2), {});
			TestTrue(TEXT("Nearer the farm than the square"), (Plan.Entry - TownFarm).Size() < (Plan.Centre - TownFarm).Size() - 20);
		});
	});

	Describe("Land that is in the way", [this]()
	{
		It("never touches the farm's plot", [this]()
		{
			const auto Grid = MakeTownMeadow();
			auto Input = MakeInput(4);
			for (int32 Y = 66; Y < 98; ++Y)
			{
				for (int32 X = 40; X < 68; ++X) Input.Kept.Add(FIntPoint(X, Y));
			}
			const auto Plan = TownLayout::Build(Grid, Input, {});
			FString Why;
			TestTrue(TEXT("Keeps its promises"), CheckPlan(Grid, Plan, Input, Why));
			if (!Why.IsEmpty()) AddError(Why);
			TestTrue(TEXT("Still a town"), Plan.CountBuildings() >= 30);
		});

		It("builds on terraces, each building on one level and every door walked to", [this]()
		{
			// Terraces a level apart every 22 tiles, with a ramp through each.
			auto Grid = MakeTownMeadow();
			constexpr int32 Terrace = 22;
			for (int32 Y = 0; Y < MapSide; ++Y)
			{
				for (int32 X = 0; X < MapSide; ++X) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetHeight(1 + X / Terrace));
			}
			for (int32 X = Terrace - 1; X < MapSide - 1; X += Terrace)
			{
				for (int32 Y = 0; Y < MapSide; ++Y)
				{
					if (Y % 14 < 3) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetSlope(TileData::MakeEdgeSlope(FIntPoint(1, 0))));
				}
			}
			for (int32 Seed = 1; Seed <= Seeds; ++Seed)
			{
				const auto Input = MakeInput(Seed);
				const auto Plan = TownLayout::Build(Grid, Input, {});
				FString Why;
				TestTrue(TEXT("Keeps its promises"), CheckPlan(Grid, Plan, Input, Why));
				if (!Why.IsEmpty()) AddError(FString::Printf(TEXT("seed %d: %s"), Seed, *Why));
				TestTrue(TEXT("A town"), Plan.CountBuildings() >= 20);
			}
		});

		It("makes a smaller town on a small piece of land, shops first", [this]()
		{
			auto Grid = MakeTownMeadow();
			Fill(Grid, FIntPoint(0, 0), FIntPoint(MapSide - 1, MapSide - 1), FTileMutation().SetType(ETileType::Water));
			Fill(Grid, TownCentre - FIntPoint(20, 18), TownCentre + FIntPoint(20, 18), FTileMutation().SetType(ETileType::Grass));
			const auto Input = MakeInput(5);
			const auto Plan = TownLayout::Build(Grid, Input, {});
			FString Why;
			TestTrue(TEXT("Keeps its promises"), CheckPlan(Grid, Plan, Input, Why));
			if (!Why.IsEmpty()) AddError(Why);
			TestTrue(TEXT("Fewer than asked"), Plan.CountBuildings() < 48);
			TestTrue(TEXT("Some"), Plan.CountBuildings() >= 8);
			TestTrue(TEXT("The store"), HasKind(Plan, ETownBuildingKind::GeneralStore));
			TestTrue(TEXT("The seed stall"), HasKind(Plan, ETownBuildingKind::SeedStall));
			TestTrue(TEXT("Homes"), HasKind(Plan, ETownBuildingKind::House));
		});

		It("gives nothing without a flat place for a square", [this]()
		{
			auto Water = MakeTownMeadow();
			Fill(Water, FIntPoint(0, 0), FIntPoint(MapSide - 1, MapSide - 1), FTileMutation().SetType(ETileType::Water));
			TestTrue(TEXT("All water"), TownLayout::Build(Water, MakeInput(1), {}).IsEmpty());

			const auto Grid = MakeTownMeadow();
			auto Outside = MakeInput(1);
			Outside.Centre = FIntPoint(-200, -200);
			TestTrue(TEXT("Off the map"), TownLayout::Build(Grid, Outside, {}).IsEmpty());
		});

		It("builds over a tree only when it is given as free ground, and never over the road", [this]()
		{
			auto Grid = MakeTownMeadow();
			TSet<FIntPoint> Trees;
			for (int32 Y = 0; Y < MapSide; Y += 3)
			{
				for (int32 X = 0; X < MapSide; X += 3)
				{
					Trees.Add(FIntPoint(X, Y));
					Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetFlag(ETileFlags::Occupied, true));
				}
			}
			Fill(Grid, FIntPoint(0, 70), FIntPoint(79, 71), FTileMutation().SetType(ETileType::Road));

			auto Input = MakeInput(6);
			const auto Blocked = TownLayout::Build(Grid, Input, {});
			FString Why;
			TestTrue(TEXT("Keeps its promises"), CheckPlan(Grid, Blocked, Input, Why));
			if (!Why.IsEmpty()) AddError(Why);

			Input.FreeGround = Trees;
			const auto Cleared = TownLayout::Build(Grid, Input, {});
			Why.Reset();
			TestTrue(TEXT("Keeps its promises with the trees free"), CheckPlan(Grid, Cleared, Input, Why));
			if (!Why.IsEmpty()) AddError(Why);
			TestEq(*this, TEXT("A full town"), Cleared.CountBuildings(), 48);
			TestTrue(TEXT("Fewer between the trees"), Blocked.CountBuildings() < Cleared.CountBuildings());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
