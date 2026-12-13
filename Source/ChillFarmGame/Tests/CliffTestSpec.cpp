// Specs for the test mountain and its route from the player's side to the summit.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CliffTest.h"
#include "TileReachability.h"

using namespace TileTestUtils;


BEGIN_DEFINE_SPEC(FCliffTestSpec, "ChillFarmGame.World.CliffTest", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCliffTestSpec)

void FCliffTestSpec::Define()
{
	It("fits at every corner without moving the ground under the player", [this]()
	{
		const auto Map = MakeLayout(31, 40);
		for (int32 X : { 0, Map.Size.X - 1 })
		{
			for (int32 Y : { 0, Map.Size.Y - 1 })
			{
				const auto Player = FIntPoint(X, Y);
				const auto Mountain = CliffTest::MakeLayout(Map, Player);
				TSet<FIntPoint> Seen;
				int32 Highest = 0;
				for (const auto& Tile : Mountain)
				{
					TestTrue(TEXT("Inside the map"), Map.Contains(Tile.Coordinates));
					Seen.Add(Tile.Coordinates);
					Highest = FMath::Max(Highest, static_cast<int32>(Tile.Height));
				}
				TestFalse(TEXT("Player untouched"), Seen.Contains(Player));
				TestEq(*this, TEXT("Distinct tiles"), Seen.Num(), Mountain.Num());
				TestEq(*this, TEXT("Default height"), Highest, 12);
			}
		}
	});

	It("joins ground, ledge and summit with one-level ramps in both directions", [this]()
	{
		const auto Map = MakeLayout(32, 32);
		for (int32 Requested = 1; Requested <= 15; ++Requested)
		{
			const int32 Levels = FMath::Clamp(Requested, 2, 14);
			for (int32 Y : { 0, Map.Size.Y - 1 })
			{
				const auto Player = FIntPoint(16, Y);
				const auto Mountain = CliffTest::MakeLayout(Map, Player, Requested);
				// Leave everything else ungenerated so no path can go around the test area.
				FTileGrid Grid(Map);
				Grid.ApplyMutation(Player, FTileMutation().SetType(ETileType::Grass));
				int32 Summit = 0, Ledge = 0;
				for (const auto& Tile : Mountain)
				{
					Grid.ApplyMutation(Tile.Coordinates, FTileMutation().SetType(ETileType::Grass)
						.SetHeight(Tile.Height).SetSlope(Tile.Slope));
					if (Tile.Slope != 0) continue;
					if (Tile.Height == Levels) ++Summit;
					if (Tile.Height == Levels / 2) ++Ledge;
				}
				TestTrue(TEXT("12 by 12 summit"), Summit >= 12 * 12);
				TestTrue(TEXT("Flat halfway turn"), Ledge >= 6);

				TArray<int32> Regions;
				TestEq(*this, TEXT("One walkable region"), TileReachability::ComputeWalkRegions(Grid, Regions), 1);
				int32 Ramps = 0;
				for (const auto& Tile : Mountain)
				{
					if (Tile.Slope == 0) continue;
					++Ramps;
					const auto Up = TileData::GetSlopeFacing(Tile.Slope);
					const auto* Low = Grid.FindTile(Tile.Coordinates - Up);
					const auto* High = Grid.FindTile(Tile.Coordinates + Up);
					TestTrue(TEXT("Raised edge"), TileData::GetSlopeShape(Tile.Slope) == ETileSlopeShape::Edge);
					TestTrue(TEXT("Low end"), Low && Low->IsGenerated() && (!Low->IsSlope() || Low->Slope == Tile.Slope)
						&& TileData::GetTopLevel(*Low) == Tile.Height);
					TestTrue(TEXT("High end"), High && High->IsGenerated()
						&& (!High->IsSlope() || High->Slope == Tile.Slope) && High->Height == Tile.Height + 1);
				}
				TestEq(*this, TEXT("Three ramps across at every level"), Ramps, 3 * Levels);
			}
		}
	});
}

#endif
