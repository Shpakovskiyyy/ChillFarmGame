#include "MineFloor.h"

#include "TileTestUtils.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMineFloorSpec, "ChillFarmGame.Farming.MineFloor", SpecFlags)
END_DEFINE_SPEC(FMineFloorSpec)

void FMineFloorSpec::Define()
{
	It("lays every rock on its own tile inside the room, off the ladder and the clay", [this]()
	{
		for (int32 Day = 1; Day <= 30; ++Day)
		{
			const auto Tiles = MineFloor::GetRockTiles(5, Day);
			TestEq(*this, TEXT("Rocks"), Tiles.Num(), MineFloor::NumRocks);
			TestEq(*this, TEXT("Different tiles"), TSet<FIntPoint>(Tiles).Num(), MineFloor::NumRocks);
			for (const auto& Tile : Tiles)
			{
				TestTrue(TEXT("Inside"), FMath::Abs(Tile.X) <= MineFloor::HalfWidth && FMath::Abs(Tile.Y) <= MineFloor::HalfDepth);
				TestTrue(TEXT("Off the ladder"), FMath::Max(FMath::Abs(Tile.X), FMath::Abs(Tile.Y)) > 1);
				TestFalse(TEXT("Off the clay"), Tile == MineFloor::ClayTile);
			}
		}
	});

	It("is the same all day and new the next", [this]()
	{
		TestTrue(TEXT("Same day"), MineFloor::GetRockTiles(5, 3) == MineFloor::GetRockTiles(5, 3));
		TestFalse(TEXT("Next day"), MineFloor::GetRockTiles(5, 3) == MineFloor::GetRockTiles(5, 4));
	});

	It("starts with whole rocks, some with gems", [this]()
	{
		int32 Gems = 0;
		constexpr int32 Days = 100;
		for (int32 Day = 1; Day <= Days; ++Day)
		{
			FMineRunSave Saved;
			MineFloor::MakeRun(5, Day).Capture(Saved);
			TestEq(*this, TEXT("Rocks"), Saved.Rocks.Num(), MineFloor::NumRocks);
			TestEq(*this, TEXT("No clay dug"), Saved.Clay, 0);
			for (const auto& Rock : Saved.Rocks)
			{
				TestFalse(TEXT("Broken"), Rock.bBroken);
				if (Rock.Carats > 0) ++Gems;
			}
		}
		// One in six of 1400 is 233.
		TestTrue(TEXT("About one in six"), Gems > 170 && Gems < 300);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
