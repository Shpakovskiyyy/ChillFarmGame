// Specs for the Village Roads pass: villages are joined to the farm, the road keeps its promises (no shore,
// no farm plot, no well), and the buildings laid out afterwards go around it. Also a report over the game's
// real pipeline: how many villages a 1024 map joins to the farm and what fits in them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BiomeTypeDataSet.h"
#include "FarmStation.h"
#include "TileFarmSites.h"
#include "TileReachability.h"
#include "TilesGenerationRuleSet.h"
#include "TileVillageSites.h"
#include "TileWorldGenerator.h"
#include "VillagePlan.h"
#include "VillagerPosts.h"
#include "VillageSchedule.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"
#include "UObject/Package.h"

using namespace TileTestUtils;

namespace VillageRoadsSpecPrivate
{
	constexpr int32 PlotSide = 8;
	const FIntPoint MapSize(64, 32);
	const FIntPoint FarmPlot(4, 12);
	const FIntPoint VillageTile(50, 16);

	FTileGrid MakeRoadsMeadow()
	{
		FTileGrid Grid(MakeLayout(MapSize.X, MapSize.Y));
		for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
		{
			Grid.ApplyMutation(Grid.GetLayout().ToTile(Index),
				FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains).SetFertility(50));
		}
		return Grid;
	}

	void FillColumns(FTileGrid& OutGrid, int32 InFromX, int32 InToX, int32 InFromY, int32 InToY, const FTileMutation& InMutation)
	{
		for (int32 Y = InFromY; Y <= InToY; ++Y) for (int32 X = InFromX; X <= InToX; ++X) OutGrid.ApplyMutation(FIntPoint(X, Y), InMutation);
	}

	FTileMutation MakeRoadsWater() { return FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water); }

	FTileGenerationContext MakeRoadsContext(FTileGrid& InGrid)
	{
		FTileGenerationContext Context(InGrid, 1);
		Context.FarmSiteSettings.PlotSize = PlotSide;
		Context.ChosenFarmSite = FarmPlot;
		Context.Villages = { VillageTile };
		return Context;
	}

	// Steps along road tiles alone from the border of the plot to the village's centre. INDEX_NONE without a way.
	int32 MeasureWay(const FTileGrid& InGrid, const FTileFarmSite& InPlot, const FIntPoint& InCentre)
	{
		const auto IsRoad = [&InGrid](const FIntPoint& InTile)
		{
			const auto* Tile = InGrid.FindTile(InTile);
			return Tile && Tile->Type == ETileType::Road;
		};
		TMap<FIntPoint, int32> Seen;
		TArray<FIntPoint> Queue;
		for (int32 Y = InPlot.Min.Y - 1; Y <= InPlot.GetMax().Y + 1; ++Y)
		{
			for (int32 X = InPlot.Min.X - 1; X <= InPlot.GetMax().X + 1; ++X)
			{
				if (!IsRoad(FIntPoint(X, Y))) continue;
				Seen.Add(FIntPoint(X, Y), 0);
				Queue.Add(FIntPoint(X, Y));
			}
		}
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Queue[Head];
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (Next == InCentre) return Seen[Tile] + 1;
				if (!IsRoad(Next) || Seen.Contains(Next)) continue;
				if (!TileReachability::CanStep(InGrid.GetTile(Tile), InGrid.GetTile(Next), Offset)) continue;
				Seen.Add(Next, Seen[Tile] + 1);
				Queue.Add(Next);
			}
		}
		return INDEX_NONE;
	}

	bool IsJoined(const FTileGrid& InGrid, const FTileFarmSite& InPlot, const FIntPoint& InCentre)
	{
		return MeasureWay(InGrid, InPlot, InCentre) != INDEX_NONE;
	}
}


BEGIN_DEFINE_SPEC(FVillageRoadsSpec, "ChillFarmGame.World.VillageRoads", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageRoadsSpec)

void FVillageRoadsSpec::Define()
{
	using namespace VillageRoadsSpecPrivate;

	Describe("The pass", [this]()
	{
		It("joins a village to a farm that has no road at all, and leaves the plot and the well's tile alone", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			auto Context = MakeRoadsContext(Grid);
			NewObject<UVillageRoadPass>()->Execute(Context);

			const auto Plot = Context.FindHomePlot();
			if (!TestTrue(TEXT("A farm"), Plot.IsSet())) return;
			TestEq(*this, TEXT("On the chosen plot"), Plot->Min, FarmPlot);
			TestTrue(TEXT("Joined"), IsJoined(Grid, Plot.GetValue(), VillageTile));
			TestEq(*this, TEXT("The well's tile"), Grid.GetTile(VillageTile).Type, ETileType::Grass);
			for (int32 Y = Plot->Min.Y; Y <= Plot->GetMax().Y; ++Y)
			{
				for (int32 X = Plot->Min.X; X <= Plot->GetMax().X; ++X) TestEq(*this, TEXT("The plot"), Grid.GetTile(FIntPoint(X, Y)).Type, ETileType::Grass);
			}
		});

		It("starts from the PlayerStart's tile when no plot is chosen", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			auto Context = MakeRoadsContext(Grid);
			Context.ChosenFarmSite = FIntPoint::NoneValue;
			Context.HomeTile = FIntPoint(10, 10);
			NewObject<UVillageRoadPass>()->Execute(Context);

			const auto Plot = Context.FindHomePlot();
			if (!TestTrue(TEXT("A farm"), Plot.IsSet())) return;
			TestEq(*this, TEXT("Around the start"), Plot->GetCenter(), Context.HomeTile);
			TestEq(*this, TEXT("Its size"), Plot->Size, 2 * FTileGenerationContext::HomeRadiusTiles + 1);
			TestTrue(TEXT("Joined"), IsJoined(Grid, Plot.GetValue(), VillageTile));
		});

		It("joins the road that is already there instead of laying a second one", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			// From beside the plot to 4 tiles before the village.
			FillColumns(Grid, 12, 45, 16, 17, FTileMutation().SetType(ETileType::Road).SetFertility(0));
			auto Context = MakeRoadsContext(Grid);
			int32 Laid = 0;
			Context.OnChange = [&Laid](const FTileChange&) { ++Laid; };
			NewObject<UVillageRoadPass>()->Execute(Context);

			TestTrue(TEXT("Joined"), IsJoined(Grid, Context.FindHomePlot().GetValue(), VillageTile));
			TestTrue(FString::Printf(TEXT("Only the last tiles are new: %d"), Laid), Laid > 0 && Laid <= 12);
		});

		It("goes around water without touching the shore", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			FillColumns(Grid, 28, 32, 0, 25, MakeRoadsWater());
			auto Context = MakeRoadsContext(Grid);
			NewObject<UVillageRoadPass>()->Execute(Context);

			TestTrue(TEXT("Joined"), IsJoined(Grid, Context.FindHomePlot().GetValue(), VillageTile));
			const auto& Layout = Grid.GetLayout();
			for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
			{
				if (Grid.GetTiles()[Index].Type != ETileType::Road) continue;
				TestFalse(TEXT("A road tile on the shore"), Grid.HasNeighborOfType(Layout.ToTile(Index), ETileType::Water));
			}
		});

		It("lays nothing for a village no road can reach", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			FillColumns(Grid, 28, 32, 0, MapSize.Y - 1, MakeRoadsWater());
			auto Context = MakeRoadsContext(Grid);
			NewObject<UVillageRoadPass>()->Execute(Context);
			TestFalse(TEXT("No road"), DescribeTypes(Grid).Contains(TEXT("P")));
			TestEq(*this, TEXT("The village stays"), Context.Villages.Num(), 1);
		});

		It("leaves room for the buildings, which keep off the road and the reserved tiles", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			auto Context = MakeRoadsContext(Grid);
			NewObject<UVillageRoadPass>()->Execute(Context);

			TArray<FIntPoint> Reserved;
			for (int32 Y = 0; Y < MapSize.Y; ++Y) for (int32 X = 54; X < MapSize.X; ++X) Reserved.Add(FIntPoint(X, Y));
			const auto Result = VillagePlan::Plan(Grid, Context.Villages, 1, {}, Reserved);
			if (!TestEq(*this, TEXT("Villages"), Result.Villages.Num(), 1)) return;

			auto bStall = false;
			for (const auto& Building : Result.Villages[0].Buildings)
			{
				bStall |= Building.Kind == EVillageBuildingKind::SeedStall;
				TestTrue(TEXT("Off the reserved tiles"), Building.GetMax().X < 54);
				for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
				{
					for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X)
					{
						TestFalse(TEXT("On a road"), Grid.GetTile(FIntPoint(X, Y)).Type == ETileType::Road);
					}
				}
			}
			TestTrue(TEXT("A seed stall"), bStall);
		});
	});

	Describe("The farm's own village", [this]()
	{
		It("is the first one, stands in its band, and is on the farm's side of the water", [this]()
		{
			auto Grid = MakeRoadsMeadow();
			// Rich land across the water would win without the rule.
			FillColumns(Grid, 40, 41, 0, MapSize.Y - 1, MakeRoadsWater());
			FillColumns(Grid, 42, MapSize.X - 1, 0, MapSize.Y - 1, FTileMutation().SetFertility(100));
			auto Context = MakeRoadsContext(Grid);
			const auto Home = Context.FindHomePlot();

			FVillageSettings Settings;
			Settings.EdgeMargin = 0;
			Settings.MinVillages = 2;
			Settings.MinSpacing = 8;
			Settings.HomeNear = 12;
			Settings.HomeFar = 50;
			Settings.MinLevelTiles = 0;
			const auto Villages = TileVillageSites::FindVillages(Grid, Settings, { Home.GetValue() }, Home);
			if (!TestEq(*this, TEXT("Villages"), Villages.Num(), 2)) return;

			const auto Distance = (Villages[0] - Home->GetCenter()).Size();
			TestTrue(FString::Printf(TEXT("In the band: %d"), Distance), Distance >= 12 && Distance <= 50);
			TestTrue(TEXT("On this side"), Villages[0].X < 40);
			TestTrue(TEXT("The other one goes where the land is best"), Villages[1].X > 41);
		});
	});

	Describe("The stall and its seller", [this]()
	{
		It("keep the same days", [this]()
		{
			const auto Hours = VillageSchedule::GetShopHours();
			constexpr int32 SeedSeller = 1;
			constexpr float WorkHour = 10.f;
			for (int32 Day = 1; Day <= 7; ++Day)
			{
				const auto bAtWork = VillageSchedule::GetPlace(SeedSeller, Day, WorkHour, false, Hours) == VillageSchedule::EVillagerLocation::Work;
				TestEq(*this, *FString::Printf(TEXT("Day %d"), Day), bAtWork, ShopHours::IsOpen(Day, WorkHour, Hours));
			}
			TestFalse(TEXT("Closed on the third day"), ShopHours::IsOpen(3, WorkHour, Hours));
			TestTrue(TEXT("Open on the sale day"), ShopHours::IsOpen(7, WorkHour, Hours));
		});
	});
}


// Not a check but a measurement; the table is in the log. See the file's head.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageReport, "ChillFarmGame.Reports.Villages", TileTestUtils::SpecFlags)

bool FVillageReport::RunTest(const FString& Parameters)
{
	constexpr int32 NumSeeds = 12;
	constexpr int32 Side = 1024;
	const auto* Biomes = LoadObject<UBiomeTypeDataSet>(nullptr, TEXT("/Game/ChillFarmGame/GenerationTest/DA_BiomesSet.DA_BiomesSet"));
	auto* Rules = LoadObject<UTilesGenerationRuleSet>(nullptr, TEXT("/Game/ChillFarmGame/GenerationTest/TileGenerationRules/DA_Tiles_GenerationRules_Default.DA_Tiles_GenerationRules_Default"));
	const auto* Generator = GetDefault<ATileWorldGenerator>();
	if (!TestNotNull(TEXT("Biomes"), Biomes) || !TestNotNull(TEXT("Rules"), Rules)) return false;

	auto Layout = Generator->MakeLayout();
	Layout.Size = FIntPoint(Side, Side);
	TArray<const UTileGenerationPass*> Passes;
	for (const UTileGenerationPass* Pass : Generator->GetPasses()) Passes.Add(Pass);

	// Twice per seed: the farm on the best site, and in the corner where the PlayerStart of GenerationTest is.
	const FIntPoint CornerHome(7, 6);
	int32 Villages = 0, Joined = 0, Stalls = 0, Shops = 0, Boards = 0, MapsWithoutVillage = 0;
	for (int32 Run = 0; Run < 2 * NumSeeds; ++Run)
	{
		const int32 Seed = 1 + Run / 2;
		const auto bCorner = Run % 2 == 1;
		FTileGrid Grid(Layout);
		FTileGenerationContext Context(Grid, Seed);
		Context.Biomes = Biomes;
		Context.DefaultRuleSet = Rules;
		Context.FarmSiteSettings = Generator->GetFarmSiteSettings();
		if (bCorner) Context.HomeTile = CornerHome;
		int32 RoadTiles = 0;
		Context.OnChange = [&RoadTiles](const FTileChange& Change) { if (Change.Context.Step == TEXT("Village Roads")) ++RoadTiles; };
		if (!TestTrue(TEXT("Generated"), TileGeneration::RunPasses(Passes, Context))) return false;

		const auto Home = Context.FindHomePlot();
		const auto Plan = VillagePlan::Plan(Grid, Context.Villages, Seed, {}, Context.GetReservedTiles());
		int32 SeedJoined = 0;
		int32 Nearest = MAX_int32;
		for (const auto& Village : Plan.Villages)
		{
			const int32 Way = Home.IsSet() ? VillageRoadsSpecPrivate::MeasureWay(Grid, Home.GetValue(), Village.Centre) : INDEX_NONE;
			if (Way != INDEX_NONE)
			{
				++SeedJoined;
				Nearest = FMath::Min(Nearest, Way);
			}
			for (const auto& Building : Village.Buildings)
			{
				if (Building.Kind == EVillageBuildingKind::SeedStall) ++Stalls;
				if (Building.Kind == EVillageBuildingKind::Noticeboard) ++Boards;
				if (Building.Kind == EVillageBuildingKind::GeneralStore || Building.Kind == EVillageBuildingKind::Smithy || Building.Kind == EVillageBuildingKind::FeedStore) ++Shops;
			}
		}
		if (SeedJoined == 0) ++MapsWithoutVillage;
		Villages += Plan.Villages.Num();
		Joined += SeedJoined;
		UE_LOG(LogTemp, Display, TEXT("Villages report, seed %d, %s: %d picked, %d laid out, %d joined to the farm, %d new road tiles, nearest %d tiles by road, %d straight to the first"),
			Seed, bCorner ? TEXT("corner") : TEXT("best site"), Context.Villages.Num(), Plan.Villages.Num(), SeedJoined, RoadTiles, Nearest,
			Home.IsSet() && !Context.Villages.IsEmpty() ? (Context.Villages[0] - Home->GetCenter()).Size() : INDEX_NONE);
	}
	UE_LOG(LogTemp, Display, TEXT("Villages report, all: %d villages, %d joined, %d stalls, %d of %d other shops, %d noticeboards, %d maps with none joined"),
		Villages, Joined, Stalls, Shops, 3 * Villages, Boards, MapsWithoutVillage);
	TestEq(*this, TEXT("Maps whose farm has no village by road"), MapsWithoutVillage, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
