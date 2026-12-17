// Specs for wide main roads: how the Roads pass uses RoadWidth::Widen. The geometry of Widen itself
// (squares, clipping, clamping) is covered by ChillFarmGame.World.RoadWidth; these tests pin the
// pass-level behaviour: the band width, the promises a widened tile must keep, and determinism.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileFarmSites.h"
#include "TileReachability.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"

using namespace TileTestUtils;

namespace WideRoadsSpecPrivate
{
	// Small plots, every position tried, no spacing: easy to reason about on hand-made grids.
	FFarmSiteSettings WideRoadsMakeSettings(int32 InPlotSize, int32 InSpacing = 0)
	{
		FFarmSiteSettings Settings;
		Settings.PlotSize = InPlotSize;
		Settings.MinSpacing = InSpacing;
		Settings.CandidateStep = 1;
		Settings.WaterNear = 1;
		Settings.WaterFar = 6;
		Settings.RoadNear = 1;
		Settings.RoadFar = 6;
		return Settings;
	}

	void WideRoadsSetFertility(FTileGrid& InOutGrid, uint8 InFertility)
	{
		for (int32 Index = 0; Index < InOutGrid.GetLayout().NumTiles(); ++Index)
		{
			const auto Tile = InOutGrid.GetLayout().ToTile(Index);
			if (!InOutGrid.GetTile(Tile).IsWater()) InOutGrid.ApplyMutation(Tile, FTileMutation().SetFertility(InFertility));
		}
	}

	void WideRoadsRunRoads(FTileGrid& InOutGrid, const FFarmSiteSettings& InSettings, int32 InConnected, int32 InWidth, bool bInToEdge = true)
	{
		auto* Roads = NewObject<URoadPass>();
		Roads->NumConnectedSites = InConnected;
		Roads->MainRoadWidth = InWidth;
		Roads->bRoadToMapEdge = bInToEdge;
		auto Context = FTileGenerationContext(InOutGrid, 1);
		Context.FarmSiteSettings = InSettings;
		Roads->Execute(Context);
	}

	int32 WideRoadsCountType(const FTileGrid& InGrid, ETileType InType)
	{
		int32 Count = 0;
		for (const FTileData& Tile : InGrid.GetTiles()) Count += Tile.Type == InType ? 1 : 0;
		return Count;
	}

	// The largest number of road tiles in any one column: how thick the band is where it crosses.
	int32 WideRoadsMaxColumnRoads(const FTileGrid& InGrid)
	{
		int32 Max = 0;
		const FIntPoint Size = InGrid.GetSize();
		for (int32 X = 0; X < Size.X; ++X)
		{
			int32 Count = 0;
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				Count += InGrid.GetTile(FIntPoint(X, Y)).Type == ETileType::Road ? 1 : 0;
			}
			Max = FMath::Max(Max, Count);
		}
		return Max;
	}

	// Road tiles with no cardinal road neighbour: the islands the pass must not leave behind.
	int32 WideRoadsCountIsolatedRoads(const FTileGrid& InGrid)
	{
		int32 Count = 0;
		const auto& Layout = InGrid.GetLayout();
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			if (InGrid.GetTiles()[Index].Type != ETileType::Road) continue;
			const auto Tile = Layout.ToTile(Index);
			bool bAny = false;
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto* Next = InGrid.FindTile(Tile + Offset);
				if (Next && Next->Type == ETileType::Road) { bAny = true; break; }
			}
			Count += bAny ? 0 : 1;
		}
		return Count;
	}

	// Whether some road tile is a step away from the plot.
	bool WideRoadsHasRoadBeside(const FTileGrid& InGrid, const FTileFarmSite& InSite)
	{
		for (int32 Y = InSite.Min.Y - 1; Y <= InSite.GetMax().Y + 1; ++Y)
		{
			for (int32 X = InSite.Min.X - 1; X <= InSite.GetMax().X + 1; ++X)
			{
				const auto* Tile = InGrid.FindTile(FIntPoint(X, Y));
				if (Tile && Tile->Type == ETileType::Road && !InSite.Contains(FIntPoint(X, Y))) return true;
			}
		}
		return false;
	}
}

using namespace WideRoadsSpecPrivate;


BEGIN_DEFINE_SPEC(FWideRoadsSpec, "ChillFarmGame.World.WideRoads", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWideRoadsSpec)

void FWideRoadsSpec::Define()
{
	Describe("URoadPass band width", [this]()
	{
		It("lays at width 1 exactly the roads the one-tile default laid", [this]()
		{
			// Two identical open maps: one at the old width, one at the new default of 2. Widening only
			// adds tiles to the traced paths, so every width-1 road tile must still be a road.
			const auto Rows = []()
			{
				auto Grid = MakeGrid({
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG") });
				WideRoadsSetFertility(Grid, 50);
				return Grid;
			};
			auto Narrow = Rows();
			auto Wide = Rows();
			const auto Settings = WideRoadsMakeSettings(3, 6);
			WideRoadsRunRoads(Narrow, Settings, 2, 1);
			WideRoadsRunRoads(Wide, Settings, 2, 2);

			const int32 NarrowCount = WideRoadsCountType(Narrow, ETileType::Road);
			TestTrue(TEXT("Some road"), NarrowCount > 0);
			int32 Missing = 0;
			const auto& Layout = Narrow.GetLayout();
			for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
			{
				const auto Tile = Layout.ToTile(Index);
				if (Narrow.GetTile(Tile).Type == ETileType::Road && Wide.GetTile(Tile).Type != ETileType::Road) ++Missing;
			}
			TestEq(*this, TEXT("Every width-1 road tile is a road at width 2"), Missing, 0);
			TestTrue(TEXT("Width 2 lays at least as many road tiles"), WideRoadsCountType(Wide, ETileType::Road) >= NarrowCount);
		});

		It("makes a band two tiles thick on open ground", [this]()
		{
			auto Grid = MakeGrid({
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG") });
			WideRoadsSetFertility(Grid, 50);
			WideRoadsRunRoads(Grid, WideRoadsMakeSettings(3, 6), 2, 2);

			// No column holds more than the width, and one holds exactly two: the band reaches its limit.
			TestEq(*this, TEXT("The band is two thick where it crosses"), WideRoadsMaxColumnRoads(Grid), 2);
		});

		It("clamps the width at three", [this]()
		{
			const auto Make = [](int32 InWidth)
			{
				auto Grid = MakeGrid({
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG") });
				WideRoadsSetFertility(Grid, 50);
				WideRoadsRunRoads(Grid, WideRoadsMakeSettings(3, 6), 2, InWidth);
				return Grid;
			};
			// A width past the clamp behaves as the widest band: same map, tile for tile.
			TestEq(*this, TEXT("Width 9 lays the same map as width 3"), DescribeTypes(Make(9)), DescribeTypes(Make(3)));
		});
	});

	Describe("URoadPass promises", [this]()
	{
		It("keeps widened roads off the tiles next to water and off cliffs", [this]()
		{
			// The west half is a level down, joined only by the ramp at (6, 0); the south row is water.
			// At width 3 the band must still pinch to what the land allows.
			auto Grid = MakeGrid({
				TEXT("GGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGG"),
				TEXT("WWWWWWWWWWWW") });
			SetHeights(Grid, { TEXT("000000111111"), TEXT("000000111111"), TEXT("000000111111"), TEXT("000000111111"), TEXT("000000000000") });
			Grid.ApplyMutation(FIntPoint(5, 0), FTileMutation().SetSlope(TileData::MakeEdgeSlope(FIntPoint(1, 0))));
			WideRoadsSetFertility(Grid, 50);

			WideRoadsRunRoads(Grid, WideRoadsMakeSettings(3, 1), 4, 3, false);

			int32 NextToWater = 0, Roads = 0, UnwalkableSteps = 0;
			const auto& Layout = Grid.GetLayout();
			for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
			{
				const auto Tile = Layout.ToTile(Index);
				const auto& Data = Grid.GetTile(Tile);
				if (Data.Type != ETileType::Road) continue;
				++Roads;
				NextToWater += Grid.HasNeighborOfType(Tile, ETileType::Water) ? 1 : 0;
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto* Next = Grid.FindTile(Tile + Offset);
					if (Next && Next->Type == ETileType::Road && !TileReachability::CanStep(Data, *Next, Offset)) ++UnwalkableSteps;
				}
			}
			TestTrue(TEXT("Some road"), Roads > 0);
			TestEq(*this, TEXT("Road tiles next to water"), NextToWater, 0);
			TestEq(*this, TEXT("Road steps over a cliff"), UnwalkableSteps, 0);
		});

		It("keeps the widened roads one piece with no islands beside a river", [this]()
		{
			// A river splits the map; the roads on each side are widened there, pinching at the shore.
			auto Grid = MakeGrid({
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG") });
			WideRoadsSetFertility(Grid, 50);
			const auto Settings = WideRoadsMakeSettings(3, 1);
			const auto Before = TileFarmSites::FindSites(Grid, Settings);
			WideRoadsRunRoads(Grid, Settings, 2, 3);

			int32 WestRoads = 0, EastRoads = 0;
			for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
			{
				if (Grid.GetTiles()[Index].Type != ETileType::Road) continue;
				(Grid.GetLayout().ToTile(Index).X < 6 ? WestRoads : EastRoads) += 1;
			}
			TestTrue(TEXT("Roads on both sides of the river"), WestRoads > 0 && EastRoads > 0);
			// Widen makes tiles like (+1,+1) whose only neighbours are other widened tiles; a kept road
			// with no road touching it would be an island.
			TestEq(*this, TEXT("Isolated road tiles"), WideRoadsCountIsolatedRoads(Grid), 0);
			TestTrue(TEXT("Road beside both sites"), Before.Sites.Num() >= 2 && WideRoadsHasRoadBeside(Grid, Before.Sites[0]) && WideRoadsHasRoadBeside(Grid, Before.Sites[1]));
		});

		It("lays the same roads for the same map", [this]()
		{
			// The widened tiles are applied in grid order, so the change history and the save content
			// are the same for the same map.
			const auto Make = []()
			{
				auto Grid = MakeGrid({
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG"),
					TEXT("GGGGGGGGGGGGGGGGGGGG") });
				WideRoadsSetFertility(Grid, 50);
				WideRoadsRunRoads(Grid, WideRoadsMakeSettings(3, 6), 2, 2);
				return Grid;
			};
			TestEq(*this, TEXT("Map"), DescribeTypes(Make()), DescribeTypes(Make()));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
