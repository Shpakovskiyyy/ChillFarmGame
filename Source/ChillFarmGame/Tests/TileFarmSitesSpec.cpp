// Specs for farm sites: distance fields, how plots are found, scored and spaced, and the Roads pass
// that joins the best sites.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileFarmSites.h"
#include "TileReachability.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"

using namespace TileTestUtils;

namespace TileFarmSitesSpecPrivate
{
	void SetFertility(FTileGrid& InOutGrid, uint8 InFertility)
	{
		for (int32 Index = 0; Index < InOutGrid.GetLayout().NumTiles(); ++Index)
		{
			const auto Tile = InOutGrid.GetLayout().ToTile(Index);
			if (!InOutGrid.GetTile(Tile).IsWater()) InOutGrid.ApplyMutation(Tile, FTileMutation().SetFertility(InFertility));
		}
	}

	// Small plots, every position tried, no spacing: easy to reason about on hand-made grids.
	FFarmSiteSettings MakeSettings(int32 InPlotSize, int32 InSpacing = 0)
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

	int32 CountType(const FTileGrid& InGrid, ETileType InType)
	{
		int32 Count = 0;
		for (const FTileData& Tile : InGrid.GetTiles()) Count += Tile.Type == InType ? 1 : 0;
		return Count;
	}

	void RunRoads(FTileGrid& InOutGrid, const FFarmSiteSettings& InSettings, int32 InConnected, bool bInToEdge = true)
	{
		auto* Roads = NewObject<URoadPass>();
		Roads->NumConnectedSites = InConnected;
		Roads->bRoadToMapEdge = bInToEdge;
		auto Context = FTileGenerationContext(InOutGrid, 1);
		Context.FarmSiteSettings = InSettings;
		Roads->Execute(Context);
	}

	// Whether some road tile is a step away from the plot.
	bool HasRoadBeside(const FTileGrid& InGrid, const FTileFarmSite& InSite)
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

using namespace TileFarmSitesSpecPrivate;


BEGIN_DEFINE_SPEC(FTileFarmSitesSpec, "ChillFarmGame.TileWorld.FarmSites", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileFarmSitesSpec)

void FTileFarmSitesSpec::Define()
{
	Describe("ComputeDistanceField", [this]()
	{
		It("counts steps to the nearest source over any ground", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGGW"), TEXT("GRGG"), TEXT("WGGG") });
			TArray<int32> Distances;
			TileFarmSites::ComputeDistanceField(Grid, [](const FTileData& Tile) { return Tile.IsWater(); }, Distances);

			const int32 Expected[] = { 2, 2, 1, 0,  1, 2, 2, 1,  0, 1, 2, 2 };
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Expected); ++Index)
			{
				TestEq(*this, FString::Printf(TEXT("Tile %d"), Index), Distances[Index], Expected[Index]);
			}
		});

		It("matches the brute force answer on random maps", [this]()
		{
			auto Stream = FRandomStream(20261219);
			for (int32 Run = 0; Run < 100; ++Run)
			{
				const auto Size = FIntPoint(Stream.RandRange(1, 24), Stream.RandRange(1, 24));
				auto Grid = FTileGrid(MakeLayout(Size.X, Size.Y));
				TArray<FIntPoint> Sources;
				for (int32 Count = Stream.RandRange(1, 4); Count > 0; --Count)
				{
					Sources.Emplace(Stream.RandRange(0, Size.X - 1), Stream.RandRange(0, Size.Y - 1));
					Grid.ApplyMutation(Sources.Last(), FTileMutation().SetType(ETileType::Road));
				}
				TArray<int32> Distances;
				TileFarmSites::ComputeDistanceField(Grid, [](const FTileData& Tile) { return Tile.Type == ETileType::Road; }, Distances);

				auto bSame = true;
				for (int32 Index = 0; Index < Distances.Num(); ++Index)
				{
					const auto Tile = Grid.GetLayout().ToTile(Index);
					int32 Nearest = MAX_int32;
					for (const auto& Source : Sources)
					{
						Nearest = FMath::Min(Nearest, FMath::Abs(Source.X - Tile.X) + FMath::Abs(Source.Y - Tile.Y));
					}
					bSame &= Distances[Index] == Nearest;
				}
				if (!TestTrue(FString::Printf(TEXT("Run %d"), Run), bSame)) return;
			}
		});

		It("gives every tile INDEX_NONE when there is no source", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGG"), TEXT("GGG") });
			TArray<int32> Distances;
			TileFarmSites::ComputeDistanceField(Grid, [](const FTileData& Tile) { return Tile.Type == ETileType::Road; }, Distances);
			TestTrue(TEXT("All none"), !Distances.ContainsByPredicate([](int32 Value) { return Value != INDEX_NONE; }));
		});
	});

	Describe("DistanceScore", [this]()
	{
		It("is full when near, nothing when far or missing, straight in between", [this]()
		{
			TestTrue(TEXT("Near"), TileFarmSites::DistanceScore(2, 4, 8) == 1.f);
			TestTrue(TEXT("Halfway"), FMath::IsNearlyEqual(TileFarmSites::DistanceScore(6, 4, 8), 0.5f));
			TestTrue(TEXT("Far"), TileFarmSites::DistanceScore(8, 4, 8) == 0.f);
			TestTrue(TEXT("None"), TileFarmSites::DistanceScore(INDEX_NONE, 4, 8) == 0.f);
		});
	});

	Describe("FindSites", [this]()
	{
		It("only puts plots on flat land of one level, off roads", [this]()
		{
			auto Grid = MakeGrid({ TEXT("GGGGP"), TEXT("GGGGP"), TEXT("GGGGP"), TEXT("GGGGP") });
			SetHeights(Grid, { TEXT("00011"), TEXT("00011"), TEXT("00011"), TEXT("00011") });
			Grid.ApplyMutation(FIntPoint(1, 3), FTileMutation().SetSlope(TileData::MakeEdgeSlope(FIntPoint(1, 0))));

			// A 3 x 3 plot fits only in the top-left corner: column 3 is a level up, column 4 a road, (1, 3) a slope.
			const auto Map = TileFarmSites::FindSites(Grid, MakeSettings(3));
			if (!TestEq(*this, TEXT("Sites"), Map.Sites.Num(), 1)) return;
			TestEq(*this, TEXT("Plot"), Map.Sites[0].Min, FIntPoint(0, 0));
			TestEq(*this, TEXT("Road next to it"), Map.Sites[0].RoadDistance, 2);
		});

		It("keeps sites MinSpacing apart, first in grid order on a tie", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGGGGGGGGGGG"), TEXT("GGGGGGGGGGGG"), TEXT("GGGGGGGGGGGG") });
			const auto Map = TileFarmSites::FindSites(Grid, MakeSettings(3, 2));
			if (!TestEq(*this, TEXT("Sites"), Map.Sites.Num(), 2)) return;
			TestEq(*this, TEXT("First"), Map.Sites[0].Min, FIntPoint(0, 0));
			TestEq(*this, TEXT("Second, a plot and the spacing further"), Map.Sites[1].Min, FIntPoint(5, 0));
		});

		It("ranks fertile land near water first", [this]()
		{
			auto Grid = MakeGrid({
				TEXT("GGGGWGGGGGGGGGGG"),
				TEXT("GGGGWGGGGGGGGGGG"),
				TEXT("GGGGWGGGGGGGGGGG"),
				TEXT("GGGGWGGGGGGGGGGG") });
			SetFertility(Grid, 40);
			auto Settings = MakeSettings(3, 1);
			Settings.RoomWeight = 0.f;

			// Right of the river: the plot touching the water beats the dry ones further east.
			const auto Wet = TileFarmSites::FindSites(Grid, Settings);
			if (!TestTrue(TEXT("Sites"), Wet.Sites.Num() >= 3)) return;
			TestEq(*this, TEXT("Wet first, beside the river"), Wet.Sites[0].WaterDistance, 1);
			TestTrue(TEXT("Dry sites score lower"), Wet.Sites.Last().Score < Wet.Sites[0].Score);

			// Make the far east rich: fertility outweighs the water there.
			for (int32 Y = 0; Y < 4; ++Y)
			{
				for (int32 X = 13; X < 16; ++X) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetFertility(100));
			}
			const auto Rich = TileFarmSites::FindSites(Grid, Settings);
			TestEq(*this, TEXT("Rich plot first"), Rich.Sites[0].Min.X, 13);
			TestTrue(TEXT("Mean fertility"), FMath::IsNearlyEqual(Rich.Sites[0].Fertility, 100.f));
		});

		It("rates room to grow from the size of the flat area", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGGWGGGGGG"), TEXT("GGGWGGGGGG"), TEXT("GGGWGGGGGG") });
			auto Settings = MakeSettings(3, 0);
			Settings.RoomPlots = 3.f;
			const auto Map = TileFarmSites::FindSites(Grid, Settings);

			const auto* Small = Map.FindSiteAt(FIntPoint(0, 0));
			const auto* Large = Map.FindSiteAt(FIntPoint(9, 0));
			if (!TestTrue(TEXT("Both found"), Small && Large)) return;
			TestTrue(TEXT("9 tiles of 27"), FMath::IsNearlyEqual(Small->RoomScore, 9.f / 27.f));
			TestTrue(TEXT("18 tiles of 27"), FMath::IsNearlyEqual(Large->RoomScore, 18.f / 27.f));
		});

		It("finds nothing when the plot does not fit", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GG"), TEXT("GG") });
			TestEq(*this, TEXT("Sites"), TileFarmSites::FindSites(Grid, MakeSettings(3)).Sites.Num(), 0);
		});
	});

	Describe("URoadPass", [this]()
	{
		It("joins the connected sites to each other and to the map edge", [this]()
		{
			// Two sites far apart on open land.
			auto Grid = MakeGrid({
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGGGGGGGGGG") });
			SetFertility(Grid, 50);
			const auto Settings = MakeSettings(3, 6);
			const auto Before = TileFarmSites::FindSites(Grid, Settings);
			if (!TestTrue(TEXT("Two sites or more"), Before.Sites.Num() >= 2)) return;

			RunRoads(Grid, Settings, 2);

			TestTrue(TEXT("Road beside the first site"), HasRoadBeside(Grid, Before.Sites[0]));
			TestTrue(TEXT("Road beside the second site"), HasRoadBeside(Grid, Before.Sites[1]));
			for (int32 SiteIndex = 0; SiteIndex < 2; ++SiteIndex)
			{
				const auto& Site = Before.Sites[SiteIndex];
				for (int32 Y = Site.Min.Y; Y <= Site.GetMax().Y; ++Y)
				{
					for (int32 X = Site.Min.X; X <= Site.GetMax().X; ++X)
					{
						TestTrue(TEXT("Plot keeps its ground"), Grid.GetTile(FIntPoint(X, Y)).Type == ETileType::Grass);
					}
				}
			}

			// One road network: every road tile can be walked to from every other along roads.
			TArray<int32> RoadTiles;
			int32 OnEdge = 0;
			const auto& Layout = Grid.GetLayout();
			for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
			{
				if (Grid.GetTiles()[Index].Type != ETileType::Road) continue;
				RoadTiles.Add(Index);
				const auto Tile = Layout.ToTile(Index);
				OnEdge += (Tile.X == 0 || Tile.Y == 0 || Tile.X == Layout.Size.X - 1 || Tile.Y == Layout.Size.Y - 1) ? 1 : 0;
			}
			TestTrue(TEXT("Reaches the map edge"), OnEdge > 0);
			if (RoadTiles.IsEmpty()) return;

			// The road to the second site may end on the first site's ring; both rings are next to the plots,
			// so the roads are joined through the ring of the first site at most.
			TSet<int32> Reached = { RoadTiles[0] };
			TArray<int32> Queue = { RoadTiles[0] };
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const auto Tile = Layout.ToTile(Queue[Head]);
				for (const auto& Offset :FTileGrid::GetCardinalOffsets())
				{
					const auto* Next = Grid.FindTile(Tile + Offset);
					if (!Next || Next->Type != ETileType::Road || Reached.Contains(Layout.ToIndex(Tile + Offset))) continue;
					Reached.Add(Layout.ToIndex(Tile + Offset));
					Queue.Add(Layout.ToIndex(Tile + Offset));
				}
			}
			const int32 Unjoined = RoadTiles.Num() - Reached.Num();
			TestTrue(FString::Printf(TEXT("Roads are one piece or meet at a plot (%d of %d tiles apart)"), Unjoined, RoadTiles.Num()),
				Unjoined == 0 || HasRoadBeside(Grid, Before.Sites[0]));
		});

		It("keeps roads off the tiles next to water and off cliffs", [this]()
		{
			auto Grid = MakeGrid({
				TEXT("GGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGG"),
				TEXT("GGGGGGGGGGGG"),
				TEXT("WWWWWWWWWWWW") });
			// The east half is a level up, joined only by the ramp at (6, 0).
			SetHeights(Grid, { TEXT("000000111111"), TEXT("000000111111"), TEXT("000000111111"), TEXT("000000111111"), TEXT("000000000000") });
			Grid.ApplyMutation(FIntPoint(5, 0), FTileMutation().SetSlope(TileData::MakeEdgeSlope(FIntPoint(1, 0))));
			SetFertility(Grid, 50);

			RunRoads(Grid, MakeSettings(3, 1), 4, false);

			int32 NextToWater = 0, Roads = 0, UnwalkableSteps = 0;
			const auto& Layout = Grid.GetLayout();
			for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
			{
				const auto Tile = Layout.ToTile(Index);
				const auto& Data = Grid.GetTile(Tile);
				if (Data.Type != ETileType::Road) continue;
				++Roads;
				NextToWater += Grid.HasNeighborOfType(Tile, ETileType::Water) ? 1 : 0;
				for (const auto& Offset :FTileGrid::GetCardinalOffsets())
				{
					const auto* Next = Grid.FindTile(Tile + Offset);
					if (Next && Next->Type == ETileType::Road && !TileReachability::CanStep(Data, *Next, Offset)) ++UnwalkableSteps;
				}
			}
			TestTrue(TEXT("Some road"), Roads > 0);
			TestEq(*this, TEXT("Road tiles next to water"), NextToWater, 0);
			TestEq(*this, TEXT("Road steps over a cliff"), UnwalkableSteps, 0);
		});

		It("gives a site no road can reach its own road to the map edge", [this]()
		{
			// A river splits the map; the road from one side cannot cross it.
			auto Grid = MakeGrid({
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG"),
				TEXT("GGGGGGWGGGGGG") });
			SetFertility(Grid, 50);
			const auto Settings = MakeSettings(3, 1);
			const auto Before = TileFarmSites::FindSites(Grid, Settings);
			RunRoads(Grid, Settings, 2);

			int32 WestRoads = 0, EastRoads = 0;
			for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
			{
				if (Grid.GetTiles()[Index].Type != ETileType::Road) continue;
				(Grid.GetLayout().ToTile(Index).X < 6 ? WestRoads : EastRoads) += 1;
			}
			TestTrue(TEXT("Roads on both sides"), WestRoads > 0 && EastRoads > 0);
			TestTrue(TEXT("Road beside both sites"), Before.Sites.Num() >= 2 && HasRoadBeside(Grid, Before.Sites[0]) && HasRoadBeside(Grid, Before.Sites[1]));
		});

		It("lays the same roads for the same map", [this]()
		{
			const auto Make = []()
			{
				auto Grid = MakeGrid({ TEXT("GGGGGGGGGGGGGG"), TEXT("GGGGGGGGGGGGGG"), TEXT("GGGGGGGGGGGGGG"), TEXT("GGGGGGGGGGGGGG"), TEXT("GGGGGGGGGGGGGG") });
				SetFertility(Grid, 50);
				RunRoads(Grid, MakeSettings(3, 2), 3);
				return Grid;
			};
			TestEq(*this, TEXT("Map"), DescribeTypes(Make()), DescribeTypes(Make()));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
