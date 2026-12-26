// Acceptance tests for the villager post rule: which tile each villager stands on,
// or indoors, for any day and hour the game knows.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageSchedule.h"
#include "VillagerPosts.h"

using namespace TileTestUtils;

namespace VillagerPostsAcceptanceSpecPrivate
{
	// The flat grass map and village centre every example shares.
	inline constexpr int32 PostsMapSize = 64;
	inline constexpr int32 PostsCentre = 16;

	// Day 2 is open, day 7 is the closed weekday (FShopHours::ClosedWeekday = 6, day 1 is weekday 0),
	// day 38 is the SeedSeller's birthday. Days 1, 38 and 75 are birthdays, day 38 only the seller's.
	inline constexpr int32 PostsOpenDay = 2;
	inline constexpr int32 PostsClosedDay = 7;
	inline constexpr int32 PostsBirthdayDay = 38;

	// Clock hours used by the examples.
	inline constexpr float PostsHomeHour = 7.f;
	inline constexpr float PostsWorkHour = 10.f;
	inline constexpr float PostsLunchHour = 12.5f;
	inline constexpr float PostsClosedDayHour = 11.f;

	// The villager indices by name: 0 Keeper, 1 SeedSeller, 2 Blacksmith.
	inline constexpr int32 Keeper = 0;
	inline constexpr int32 SeedSeller = 1;
	inline constexpr int32 Blacksmith = 2;

	// The six footprints of the example village, in building order.
	struct FPostsFootprint
	{
		EVillageBuildingKind Kind;
		FIntPoint NW;
		FIntPoint Size;
		ETileDirection Facing;
	};

	const FPostsFootprint PostsFootprints[] = {
		{ EVillageBuildingKind::Well,         FIntPoint(16, 16), FIntPoint(1, 1), ETileDirection::South },
		{ EVillageBuildingKind::GeneralStore, FIntPoint(20, 10), FIntPoint(3, 3), ETileDirection::West },
		{ EVillageBuildingKind::SeedStall,    FIntPoint(10, 20), FIntPoint(2, 2), ETileDirection::North },
		{ EVillageBuildingKind::Smithy,       FIntPoint(10,  8), FIntPoint(3, 3), ETileDirection::South },
		{ EVillageBuildingKind::House,        FIntPoint( 4, 14), FIntPoint(3, 3), ETileDirection::East },
		{ EVillageBuildingKind::House,        FIntPoint(22, 20), FIntPoint(3, 3), ETileDirection::West },
	};

	// Flat grass everywhere.
	FTileGrid MakePostsFlatMap()
	{
		FTileGrid Grid(MakeLayout(PostsMapSize, PostsMapSize));
		for (int32 Y = 0; Y < PostsMapSize; ++Y)
		{
			for (int32 X = 0; X < PostsMapSize; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation()
					.SetType(ETileType::Grass)
					.SetBiome(EBiomeType::Plains));
			}
		}
		return Grid;
	}

	// Marks every footprint tile of the plan Occupied, like the village subsystem does at run time.
	void MarkPostsOccupied(FTileGrid& InOutGrid, const TArray<FVillageBuilding>& InBuildings)
	{
		for (const auto& Building : InBuildings)
		{
			for (int32 Y = Building.NW.Y; Y < Building.NW.Y + Building.Size.Y; ++Y)
			{
				for (int32 X = Building.NW.X; X < Building.NW.X + Building.Size.X; ++X)
				{
					InOutGrid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetFlag(ETileFlags::Occupied, true));
				}
			}
		}
	}

	// The example village: flat map, centre (16,16), footprints above, footprint tiles Occupied.
	FVillagePlan MakePostsPlan()
	{
		FVillagePlan Plan;
		Plan.Centre = FIntPoint(PostsCentre, PostsCentre);
		for (const auto& Footprint : PostsFootprints)
		{
			FVillageBuilding Placed;
			Placed.Kind = Footprint.Kind;
			Placed.NW = Footprint.NW;
			Placed.Size = Footprint.Size;
			Placed.Facing = Footprint.Facing;
			Plan.Buildings.Add(Placed);
		}
		return Plan;
	}

	// The example village with its flat map. OutGrid carries the Occupied flags.
	FVillagePlan MakePostsVillage(FTileGrid& OutGrid)
	{
		OutGrid = MakePostsFlatMap();
		FVillagePlan Plan = MakePostsPlan();
		MarkPostsOccupied(OutGrid, Plan.Buildings);
		return Plan;
	}

	// A plan with the buildings whose kind is not InDrop, in order.
	FVillagePlan MakePostsPlanWithout(const TArray<FVillageBuilding>& InBuildings, EVillageBuildingKind InDrop)
	{
		FVillagePlan Plan;
		for (const auto& Building : InBuildings)
		{
			if (Building.Kind != InDrop) Plan.Buildings.Add(Building);
		}
		return Plan;
	}

	// Checks one villager's post: indoors or not, and on which tile.
	void CheckPosts(FAutomationTestBase& Test, const FString& InWho, const FVillagerPost& InPost,
		bool bInIndoors, const FIntPoint& InTile)
	{
		Test.TestTrue(FString::Printf(TEXT("%s is %s"), *InWho, InPost.bIndoors ? TEXT("indoors") : TEXT("outdoors")),
			InPost.bIndoors == bInIndoors);
		TestEq(Test, FString::Printf(TEXT("%s tile"), *InWho), InPost.Tile, InTile);
	}
}


BEGIN_DEFINE_SPEC(FVillagerPostsAcceptanceSpec, "ChillFarmGame.WorldGeneration.VillagerPosts", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillagerPostsAcceptanceSpec)

void FVillagerPostsAcceptanceSpec::Define()
{
	using namespace VillagerPostsAcceptanceSpecPrivate;

	It("puts the door tile just outside the facing middle of every building", [this]()
	{
		const auto Plan = MakePostsPlan();
		TestEq(*this, TEXT("GeneralStore door"), VillagePosts::GetDoorTile(Plan.Buildings[1]), FIntPoint(19, 11));
		TestEq(*this, TEXT("SeedStall door"), VillagePosts::GetDoorTile(Plan.Buildings[2]), FIntPoint(11, 19));
		TestEq(*this, TEXT("Smithy door"), VillagePosts::GetDoorTile(Plan.Buildings[3]), FIntPoint(11, 11));
		TestEq(*this, TEXT("first House door"), VillagePosts::GetDoorTile(Plan.Buildings[4]), FIntPoint(7, 15));
		TestEq(*this, TEXT("second House door"), VillagePosts::GetDoorTile(Plan.Buildings[5]), FIntPoint(21, 21));
	});

	It("day 2 at 10:00, dry: every villager is outdoors at their workplace door", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false);
		TestEq(*this, TEXT("posts count"), Posts.Num(), static_cast<int32>(VillageSchedule::VillagerCount));
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], false, FIntPoint(19, 11));
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], false, FIntPoint(11, 19));
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], false, FIntPoint(11, 11));
	});

	It("day 2 at 7:00: every villager is indoors, on their house door", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsHomeHour, false);
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], true, FIntPoint(7, 15));
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], true, FIntPoint(21, 21));
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], true, FIntPoint(7, 15));
	});

	It("day 2 at 12:30, dry: the square, in order around the centre", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsLunchHour, false);
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], false, FIntPoint(17, 16));
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], false, FIntPoint(16, 17));
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], false, FIntPoint(15, 16));
	});

	It("day 2 at 12:30, raining: at work, the same tiles as at 10:00", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		const auto Raining = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsLunchHour, true);
		const auto Dry = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false);
		// The feed seller has no store in this village.
		for (int32 Villager = 0; Villager <= Blacksmith; ++Villager)
		{
			TestEq(*this, TEXT("raining post tile"), Raining[Villager].Tile, Dry[Villager].Tile);
			TestTrue(TEXT("raining post is outdoors"), !Raining[Villager].bIndoors);
		}
		CheckPosts(*this, TEXT("Keeper"), Raining[Keeper], false, FIntPoint(19, 11));
		CheckPosts(*this, TEXT("SeedSeller"), Raining[SeedSeller], false, FIntPoint(11, 19));
		CheckPosts(*this, TEXT("Blacksmith"), Raining[Blacksmith], false, FIntPoint(11, 11));
	});

	It("day 7 at 11:00: dry puts everyone on the square, raining indoors", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		const auto Dry = VillagePosts::GetPosts(Plan, Grid, PostsClosedDay, PostsClosedDayHour, false);
		CheckPosts(*this, TEXT("dry Keeper"), Dry[Keeper], false, FIntPoint(17, 16));
		CheckPosts(*this, TEXT("dry SeedSeller"), Dry[SeedSeller], false, FIntPoint(16, 17));
		CheckPosts(*this, TEXT("dry Blacksmith"), Dry[Blacksmith], false, FIntPoint(15, 16));

		const auto Raining = VillagePosts::GetPosts(Plan, Grid, PostsClosedDay, PostsClosedDayHour, true);
		CheckPosts(*this, TEXT("raining Keeper"), Raining[Keeper], true, FIntPoint(7, 15));
		CheckPosts(*this, TEXT("raining SeedSeller"), Raining[SeedSeller], true, FIntPoint(21, 21));
		CheckPosts(*this, TEXT("raining Blacksmith"), Raining[Blacksmith], true, FIntPoint(7, 15));
	});

	It("day 38 is the SeedSeller's birthday: indoors at home, the others at work", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsBirthdayDay, PostsWorkHour, false);
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], true, FIntPoint(21, 21));
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], false, FIntPoint(19, 11));
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], false, FIntPoint(11, 11));
	});

	It("an Occupied square tile moves the next villager on", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);
		Grid.ApplyMutation(FIntPoint(17, 16), FTileMutation().SetFlag(ETileFlags::Occupied, true));

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsLunchHour, false);
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], false, FIntPoint(16, 17));
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], false, FIntPoint(15, 16));
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], false, FIntPoint(16, 15));
	});

	It("an Occupied door tile moves the villager beside it, and home when nothing around is free", [this]()
	{
		FTileGrid Grid;
		const auto Plan = MakePostsVillage(Grid);

		// The store's door is (19, 11). (19, 10) and (19, 12) are as near: the first in reading order.
		Grid.ApplyMutation(FIntPoint(19, 11), FTileMutation().SetFlag(ETileFlags::Occupied, true));
		CheckPosts(*this, TEXT("Keeper beside the door"), VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false)[Keeper], false, FIntPoint(19, 10));

		for (int32 Y = 9; Y <= 13; ++Y)
		{
			for (int32 X = 19; X <= 23; ++X) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetFlag(ETileFlags::Occupied, true));
		}
		CheckPosts(*this, TEXT("Keeper"), VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false)[Keeper], true, FIntPoint(7, 15));
	});

	It("the others work outside their own house, and the feed seller at the feed store", [this]()
	{
		FTileGrid Grid;
		auto Plan = MakePostsVillage(Grid);
		constexpr int32 FeedSeller = 3;
		constexpr int32 Weaver = 4;
		constexpr int32 Gardener = 5;

		const auto Working = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false);
		CheckPosts(*this, TEXT("FeedSeller without a store"), Working[FeedSeller], true, FIntPoint(21, 21));
		CheckPosts(*this, TEXT("Weaver"), Working[Weaver], false, FIntPoint(7, 15));
		CheckPosts(*this, TEXT("Gardener"), Working[Gardener], false, FIntPoint(21, 21));

		const auto Raining = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, true);
		CheckPosts(*this, TEXT("Weaver in the rain"), Raining[Weaver], true, FIntPoint(7, 15));

		// Everybody finds a tile of their own around the well.
		TSet<FIntPoint> Tiles;
		for (const auto& Post : VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsLunchHour, false)) if (!Post.bIndoors) Tiles.Add(Post.Tile);
		TestEq(*this, TEXT("On the square"), Tiles.Num(), static_cast<int32>(VillageSchedule::VillagerCount));

		auto& Store = Plan.Buildings.AddDefaulted_GetRef();
		Store.Kind = EVillageBuildingKind::FeedStore;
		Store.NW = FIntPoint(24, 14);
		Store.Size = FIntPoint(3, 3);
		Store.Facing = ETileDirection::West;
		CheckPosts(*this, TEXT("FeedSeller"), VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false)[FeedSeller], false, FIntPoint(23, 15));
	});

	It("without the Smithy the Blacksmith is indoors, as at home", [this]()
	{
		FTileGrid Grid;
		const auto Full = MakePostsVillage(Grid);
		const auto Plan = MakePostsPlanWithout(Full.Buildings, EVillageBuildingKind::Smithy);

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsWorkHour, false);
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], true, FIntPoint(7, 15));
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], false, FIntPoint(19, 11));
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], false, FIntPoint(11, 19));
	});

	It("without houses the Keeper is indoors at the workplace door", [this]()
	{
		FTileGrid Grid;
		const auto Full = MakePostsVillage(Grid);
		const auto Plan = MakePostsPlanWithout(Full.Buildings, EVillageBuildingKind::House);

		const auto Posts = VillagePosts::GetPosts(Plan, Grid, PostsOpenDay, PostsHomeHour, false);
		CheckPosts(*this, TEXT("Keeper"), Posts[Keeper], true, FIntPoint(19, 11));
		CheckPosts(*this, TEXT("SeedSeller"), Posts[SeedSeller], true, FIntPoint(11, 19));
		CheckPosts(*this, TEXT("Blacksmith"), Posts[Blacksmith], true, FIntPoint(11, 11));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
