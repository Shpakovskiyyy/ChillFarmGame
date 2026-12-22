// Acceptance tests for the placeholder boxes of the village buildings: where each box is in the
// world, how big it is and how far it is turned. One test per example of the rule.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "VillageLayout.h"
#include "VillageBoxes.h"

using namespace TileTestUtils;

namespace VillageBoxesAcceptanceSpecPrivate
{
	// Every example uses a 64 x 64 map with a tile of 100 world units and a level of 100 units, unless
	// a test says otherwise.
	inline constexpr int32 BoxesMapSize = 64;
	inline constexpr float BoxesTileSize = 100.f;
	inline constexpr float BoxesLevelHeight = 100.f;

	// The examples are compared to 0.01.
	inline constexpr float BoxesTolerance = 0.01f;

	// The sizes of the footprints the examples use, in tiles.
	inline constexpr int32 BoxesSide1 = 1;
	inline constexpr int32 BoxesSide2 = 2;
	inline constexpr int32 BoxesSide3 = 3;

	// The door box: 10 deep along the front axis, 60 wide, 180 high.
	const inline FVector BoxesDoorHalfSize(5.f, 30.f, 90.f);

	FTileGridLayout MakeBoxesLayout(const FVector& InOrigin = FVector::ZeroVector)
	{
		FTileGridLayout Layout;
		Layout.Size = FIntPoint(BoxesMapSize, BoxesMapSize);
		Layout.TileSize = BoxesTileSize;
		Layout.LevelHeight = BoxesLevelHeight;
		Layout.Origin = InOrigin;
		return Layout;
	}

	FVillageBuilding MakeBoxesBuilding(EVillageBuildingKind InKind, const FIntPoint& InNW, int32 InSide,
		ETileDirection InFacing)
	{
		FVillageBuilding Building;
		Building.Kind = InKind;
		Building.NW = InNW;
		Building.Size = FIntPoint(InSide, InSide);
		Building.Facing = InFacing;
		return Building;
	}

	bool BoxesClose(const FVector& InActual, const FVector& InExpected)
	{
		return FMath::IsNearlyEqual(InActual.X, InExpected.X, BoxesTolerance)
			&& FMath::IsNearlyEqual(InActual.Y, InExpected.Y, BoxesTolerance)
			&& FMath::IsNearlyEqual(InActual.Z, InExpected.Z, BoxesTolerance);
	}

	// One whole result: the body's centre, half size and yaw, and the door's when there is one.
	void CheckBoxes(FAutomationTestBase& Test, const FString& InWhat, const FVillageBuildingBoxes& InResult,
		const FVector& InBodyCentre, const FVector& InBodyHalfSize, float InYaw, bool bInHasDoor,
		const FVector& InDoorCentre, const FVector& InDoorHalfSize)
	{
		Test.TestTrue(InWhat + TEXT(" body centre"), BoxesClose(InResult.Body.Centre, InBodyCentre));
		Test.TestTrue(InWhat + TEXT(" body half size"), BoxesClose(InResult.Body.HalfSize, InBodyHalfSize));
		Test.TestTrue(InWhat + TEXT(" body yaw"), FMath::IsNearlyEqual(InResult.Body.Yaw, InYaw, BoxesTolerance));

		const bool bHasDoor = InResult.Door.IsSet();
		Test.TestTrue(InWhat + TEXT(" door present"), bHasDoor == bInHasDoor);
		if (!bInHasDoor) return;

		const auto& Door = InResult.Door.GetValue();
		Test.TestTrue(InWhat + TEXT(" door centre"), BoxesClose(Door.Centre, InDoorCentre));
		Test.TestTrue(InWhat + TEXT(" door half size"), BoxesClose(Door.HalfSize, InDoorHalfSize));
	}
}


BEGIN_DEFINE_SPEC(FVillageBoxesAcceptanceSpec, "ChillFarmGame.WorldGeneration.VillageBoxes", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageBoxesAcceptanceSpec)

void FVillageBoxesAcceptanceSpec::Define()
{
	using namespace VillageBoxesAcceptanceSpecPrivate;

	Describe("A 64 x 64 map, tiles of 100, levels of 100", [this]()
	{
		It("boxes a 3x3 general store at level 2, facing West", [this]()
		{
			const auto Layout = MakeBoxesLayout();
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::GeneralStore, FIntPoint(20, 10), BoxesSide3, ETileDirection::West);
			const auto Result = VillageBoxes::Place(Building, Layout, 2);

			CheckBoxes(*this, TEXT("GeneralStore"), Result,
				FVector(2150, 1150, 400), FVector(140, 140, 200), 180.f, true,
				FVector(2010, 1150, 290), BoxesDoorHalfSize);
		});

		It("boxes a 2x2 seed stall at level 0, facing North", [this]()
		{
			const auto Layout = MakeBoxesLayout();
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::SeedStall, FIntPoint(10, 20), BoxesSide2, ETileDirection::North);
			const auto Result = VillageBoxes::Place(Building, Layout, 0);

			CheckBoxes(*this, TEXT("SeedStall"), Result,
				FVector(1100, 2100, 125), FVector(90, 90, 125), 270.f, true,
				FVector(1100, 2010, 90), BoxesDoorHalfSize);
		});

		It("boxes a 3x3 house at level 1, facing East", [this]()
		{
			const auto Layout = MakeBoxesLayout();
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::House, FIntPoint(4, 14), BoxesSide3, ETileDirection::East);
			const auto Result = VillageBoxes::Place(Building, Layout, 1);

			CheckBoxes(*this, TEXT("House"), Result,
				FVector(550, 1550, 275), FVector(140, 140, 175), 0.f, true,
				FVector(690, 1550, 190), BoxesDoorHalfSize);
		});

		It("boxes a 3x3 smithy at level 0, facing South, and its door", [this]()
		{
			const auto Layout = MakeBoxesLayout();
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::Smithy, FIntPoint(10, 8), BoxesSide3, ETileDirection::South);
			const auto Result = VillageBoxes::Place(Building, Layout, 0);

			TestTrue(TEXT("Smithy door is there"), Result.Door.IsSet());
			if (!Result.Door.IsSet()) return;

			const auto& Door = Result.Door.GetValue();
			TestTrue(TEXT("Smithy door centre"), BoxesClose(Door.Centre, FVector(1150, 1090, 90)));
			TestTrue(TEXT("Smithy door yaw"), FMath::IsNearlyEqual(Door.Yaw, 90.f, BoxesTolerance));
		});

		It("boxes a 1x1 well with no door", [this]()
		{
			const auto Layout = MakeBoxesLayout();
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::Well, FIntPoint(16, 16), BoxesSide1, ETileDirection::South);
			const auto Result = VillageBoxes::Place(Building, Layout, 0);

			TestTrue(TEXT("Well body centre"), BoxesClose(Result.Body.Centre, FVector(1650, 1650, 50)));
			TestTrue(TEXT("Well body half size"), BoxesClose(Result.Body.HalfSize, FVector(40, 40, 50)));
			TestFalse(TEXT("Well has no door"), Result.Door.IsSet());
		});

		It("boxes a 1x1 noticeboard with no door", [this]()
		{
			const auto Layout = MakeBoxesLayout();
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::Noticeboard, FIntPoint(18, 16), BoxesSide1, ETileDirection::West);
			const auto Result = VillageBoxes::Place(Building, Layout, 0);

			TestTrue(TEXT("Noticeboard body centre"), BoxesClose(Result.Body.Centre, FVector(1850, 1650, 75)));
			TestTrue(TEXT("Noticeboard body half size"), BoxesClose(Result.Body.HalfSize, FVector(40, 40, 75)));
			TestFalse(TEXT("Noticeboard has no door"), Result.Door.IsSet());
		});
	});

	Describe("A layout that is not at the origin and does not have levels of 100", [this]()
	{
		It("moves every centre of the general store by the layout's origin", [this]()
		{
			const auto Layout = MakeBoxesLayout(FVector(1000, -500, 50));
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::GeneralStore, FIntPoint(20, 10), BoxesSide3, ETileDirection::West);
			const auto Result = VillageBoxes::Place(Building, Layout, 2);

			TestTrue(TEXT("GeneralStore body centre with the origin moved"), BoxesClose(Result.Body.Centre, FVector(3150, 650, 450)));
		});

		It("puts a level at LevelHeight instead of at LevelHeight 100", [this]()
		{
			FTileGridLayout Layout = MakeBoxesLayout();
			Layout.LevelHeight = 50.f;
			const auto Building = MakeBoxesBuilding(EVillageBuildingKind::GeneralStore, FIntPoint(20, 10), BoxesSide3, ETileDirection::West);
			const auto Result = VillageBoxes::Place(Building, Layout, 2);

			TestTrue(TEXT("GeneralStore body centre Z with levels of 50"), FMath::IsNearlyEqual(Result.Body.Centre.Z, 300.f, BoxesTolerance));
			TestTrue(TEXT("GeneralStore door centre Z with levels of 50"), Result.Door.IsSet());
			if (Result.Door.IsSet())
			{
				TestTrue(TEXT("GeneralStore door centre Z with levels of 50"), FMath::IsNearlyEqual(Result.Door.GetValue().Centre.Z, 190.f, BoxesTolerance));
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
