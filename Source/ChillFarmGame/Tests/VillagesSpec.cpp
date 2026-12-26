// Specs for village placement: how a tile is scored, how many villages a map gets, how far apart they
// stand, and that the Villages pass derives them from the finished map without changing any tile.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileFarmSites.h"
#include "TileVillageSites.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationPasses.h"

using namespace TileTestUtils;

namespace VillagePlacementSpecPrivate
{
	// Bands and weights fixed by the spec, not inherited from the struct defaults.
	FVillageSettings MakeVillageScoreSettings()
	{
		FVillageSettings Settings;
		Settings.RoadWeight = 0.5f;
		Settings.WaterWeight = 0.3f;
		Settings.FertilityWeight = 0.2f;
		Settings.RoadNear = 2;
		Settings.RoadFar = 48;
		Settings.WaterNear = 2;
		Settings.WaterFar = 48;
		Settings.MinLevelTiles = 0;
		return Settings;
	}

	// A 16 x 16 plain field of rich grass: every candidate scores the same, so only count and spacing
	// are under test. 256 tiles with DensitySide 8 asks for exactly 4 villages.
	FTileGrid MakeRichFieldGrid()
	{
		FTileGrid Grid(MakeLayout(16, 16));
		for (int32 Y = 0; Y < 16; ++Y)
		{
			for (int32 X = 0; X < 16; ++X)
			{
				Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation()
					.SetType(ETileType::Grass)
					.SetBiome(EBiomeType::Plains)
					.SetFertility(100));
			}
		}
		return Grid;
	}

	FString DescribeVillages(const TArray<FIntPoint>& InVillages)
	{
	 FString Result;
		for (const auto& Village : InVillages) Result += Village.ToString() + TEXT(";");
		return Result;
	}

	// Gives a context what the default test passes need, as every pipeline spec does.
	void SetUpVillageRunContext(FTileGenerationContext& OutContext, const FTestWorldData& InData)
	{
		OutContext.Biomes = InData.Biomes;
		OutContext.DefaultRuleSet = InData.DefaultRules;
		OutContext.FarmSiteSettings = MakeTestSiteSettings();
	}
}

using namespace VillagePlacementSpecPrivate;


BEGIN_DEFINE_SPEC(FTileVillagesSpec, "ChillFarmGame.World.Villages", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileVillagesSpec)

void FTileVillagesSpec::Define()
{
	Describe("ScoreTile", [this]()
	{
		It("rewards road near, then water near, then fertility", [this]()
		{
			const auto ScoreSettings = MakeVillageScoreSettings();

			// Road at Near (1), water at Near (1), fertility 50 of 100 (0.5): 100 * (0.5 + 0.3 + 0.1) = 90.
			TestTrue(TEXT("Both near"), FMath::IsNearlyEqual(TileVillageSites::ScoreTile(2, 2, 50.f, ScoreSettings), 90.f));

			// Water at Far scores 0: 100 * (0.5 + 0 + 0.1) = 60. Same when the map has no water at all.
			TestTrue(FString::Printf(TEXT("Water far: %.2f"), TileVillageSites::ScoreTile(2, 48, 50.f, ScoreSettings)),
				FMath::IsNearlyEqual(TileVillageSites::ScoreTile(2, 48, 50.f, ScoreSettings), 60.f));
			TestTrue(FString::Printf(TEXT("No water on the map: %.2f"), TileVillageSites::ScoreTile(2, INDEX_NONE, 50.f, ScoreSettings)),
				FMath::IsNearlyEqual(TileVillageSites::ScoreTile(2, INDEX_NONE, 50.f, ScoreSettings), 60.f));

			// No road anywhere scores 0 for that part: 100 * (0 + 0.3 + 0.1) = 40.
			TestTrue(TEXT("No road on the map"), FMath::IsNearlyEqual(TileVillageSites::ScoreTile(INDEX_NONE, 2, 50.f, ScoreSettings), 40.f));
		});

		It("clamps the fertility input to 0..100", [this]()
		{
			const auto ScoreSettings = MakeVillageScoreSettings();
			// Both distances at Far: only the fertility part counts. 0.2 of the clamped value, times 100.
			TestTrue(TEXT("Negative fertility counts as 0"), FMath::IsNearlyEqual(TileVillageSites::ScoreTile(48, 48, -10.f, ScoreSettings), 0.f));
			TestTrue(TEXT("Fertility over 100 counts as 100"), FMath::IsNearlyEqual(TileVillageSites::ScoreTile(48, 48, 150.f, ScoreSettings), 20.f));
		});
	});

	Describe("FindVillages", [this]()
	{
		It("places exactly the area-scaled count, MinSpacing apart", [this]()
		{
			auto Settings = MakeVillageScoreSettings();
			Settings.MinVillages = 0;
			Settings.DensitySide = 8;      // 16 x 16 = 256 tiles, one per 8 x 8: 4 villages.
			Settings.MinSpacing = 6;       // Euclidean: dx * dx + dy * dy >= 36 between any two.
			Settings.CandidateStep = 1;
			Settings.EdgeMargin = 0;

			const auto Grid = MakeRichFieldGrid();
			const auto Villages = TileVillageSites::FindVillages(Grid, Settings);
			if (!TestEq(*this, TEXT("Villages"), Villages.Num(), 4)) return;

			for (int32 Index = 0; Index < Villages.Num(); ++Index)
			{
				const auto& Village = Villages[Index];
				TestTrue(TEXT("Flat walkable land"), TileFarmSites::IsFlatLand(Grid.GetTile(Village)));
				for (int32 Other = Index + 1; Other < Villages.Num(); ++Other)
				{
					const int32 DX = Villages[Other].X - Village.X;
					const int32 DY = Villages[Other].Y - Village.Y;
					TestTrue(FString::Printf(TEXT("Spacing between %s and %s"), *Village.ToString(), *Villages[Other].ToString()),
						DX * DX + DY * DY >= Settings.MinSpacing * Settings.MinSpacing);
				}
			}
		});

		It("counts the level tiles a village could build on", [this]()
		{
			FTileGrid Grid(MakeLayout(40, 40));
			for (int32 Y = 0; Y < 40; ++Y)
			{
				for (int32 X = 0; X < 40; ++X) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(X == 20 ? ETileType::Water : ETileType::Grass));
			}
			FTileFarmSite Plot;
			Plot.Min = FIntPoint(16, 16);
			Plot.Size = 4;
			// 29 x 29 around the first, less a water column. The second reaches 15 tiles in from the corner.
			const TArray<FIntPoint> Centres = { FIntPoint(19, 19), FIntPoint(0, 0) };
			const auto Free = TileVillageSites::CountLevelTiles(Grid, Centres);
			TestEq(*this, TEXT("In the open"), Free[0], 29 * 29 - 29);
			TestEq(*this, TEXT("In the corner"), Free[1], 15 * 15);
			TestEq(*this, TEXT("Without the plot"), TileVillageSites::CountLevelTiles(Grid, Centres, { Plot })[0], 29 * 29 - 29 - 16);
		});

		It("prefers a place with room over a better one without, and still takes that when there is no other", [this]()
		{
			// Rich land in a strip four tiles wide, plain land everywhere right of the water.
			FTileGrid Grid(MakeLayout(64, 40));
			for (int32 Y = 0; Y < 40; ++Y)
			{
				for (int32 X = 0; X < 64; ++X)
				{
					const auto bWater = X >= 4 && X < 20;
					Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(bWater ? ETileType::Water : ETileType::Grass).SetFertility(X < 4 ? 100 : 10));
				}
			}
			auto Settings = MakeVillageScoreSettings();
			Settings.MinVillages = 1;
			Settings.DensitySide = 512;
			Settings.EdgeMargin = 0;
			Settings.MinLevelTiles = 360;
			const auto Roomy = TileVillageSites::FindVillages(Grid, Settings);
			if (TestEq(*this, TEXT("Villages"), Roomy.Num(), 1)) TestTrue(TEXT("Where there is room"), Roomy[0].X >= 20);

			Settings.MinLevelTiles = 29 * 29 + 1;
			const auto Cramped = TileVillageSites::FindVillages(Grid, Settings);
			if (TestEq(*this, TEXT("Still a village"), Cramped.Num(), 1)) TestTrue(TEXT("On the best land"), Cramped[0].X < 4);
		});

		It("never places a village on water, a road or a good farm plot", [this]()
		{
			// 32 x 8 field: a water column at X 16, a road row at Y 4, and one good 6 x 6 plot at (20, 1).
			FTileGrid Grid(MakeLayout(32, 8));
			for (int32 Y = 0; Y < 8; ++Y)
			{
				for (int32 X = 0; X < 32; ++X)
				{
					const ETileType Type = X == 16 ? ETileType::Water : (Y == 4 ? ETileType::Road : ETileType::Grass);
					Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation()
						.SetType(Type)
						.SetBiome(Type == ETileType::Water ? EBiomeType::Water : EBiomeType::Plains));
				}
			}

			FTileFarmSite Plot;
			Plot.Min = FIntPoint(20, 1);
			Plot.Size = 6;
			Plot.Score = 100;

			auto Settings = MakeVillageScoreSettings();
			Settings.MinVillages = 0;
			Settings.DensitySide = 8;      // 256 tiles: 4 villages.
			Settings.MinSpacing = 0;
			Settings.CandidateStep = 1;
			Settings.EdgeMargin = 0;

			const auto Villages = TileVillageSites::FindVillages(Grid, Settings, { Plot });
			if (!TestEq(*this, TEXT("Villages"), Villages.Num(), 4)) return;

			for (const auto& Village : Villages)
			{
				TestEq(*this, TEXT("On grass, not water or road"), Grid.GetTile(Village).Type, ETileType::Grass);
				TestTrue(FString::Printf(TEXT("Outside the plot: %s"), *Village.ToString()), !Plot.Contains(Village));
			}
		});

		It("gives the same villages for the same grid, and never more than the area allows", [this]()
		{
			auto Settings = MakeVillageScoreSettings();
			Settings.MinVillages = 0;
			Settings.DensitySide = 8;
			Settings.MinSpacing = 6;
			Settings.CandidateStep = 1;
			Settings.EdgeMargin = 0;

			const auto First = TileVillageSites::FindVillages(MakeRichFieldGrid(), Settings);
			const auto Second = TileVillageSites::FindVillages(MakeRichFieldGrid(), Settings);
			TestEq(*this, TEXT("Same villages twice"), DescribeVillages(Second), DescribeVillages(First));

			// A spacing no two villages on the field can honour leaves at most one, never more than the
			// area-scaled count asks for.
			Settings.MinSpacing = 1000;
			const auto Crowded = TileVillageSites::FindVillages(MakeRichFieldGrid(), Settings);
			TestTrue(TEXT("Never more than NumVillages"), Crowded.Num() <= 4);
		});
	});

	Describe("UVillagePass", [this]()
	{
		It("fills the context's villages and changes no tile", [this]()
		{
			const FTestWorldData Data = MakeTestWorldData();

			FString WithVillageTypes;
			int32 WithVillageSites = 0;
			int32 VillageCount = 0;
			{
				const auto Passes = MakeDefaultPasses(4, true);
				FTileGrid Grid(MakeLayout(64, 64));
				FTileGenerationContext Context(Grid, 7);
				SetUpVillageRunContext(Context, Data);
				TestTrue(TEXT("RunPasses"), TileGeneration::RunPasses(Passes.List(), Context));
				VillageCount = Context.Villages.Num();
				WithVillageTypes = DescribeTypes(Grid);
				WithVillageSites = Context.FarmSites.Num();
			}
			TestTrue(TEXT("The pipeline places villages"), VillageCount > 0);

			// The same run without the pass: the map must be identical, so the pass changes no tile.
			{
				const auto Passes = MakeDefaultPasses(4, false);
				FTileGrid Grid(MakeLayout(64, 64));
				FTileGenerationContext Context(Grid, 7);
				SetUpVillageRunContext(Context, Data);
				TestTrue(TEXT("RunPasses without the pass"), TileGeneration::RunPasses(Passes.List(), Context));
				TestEq(*this, TEXT("Same map"), DescribeTypes(Grid), WithVillageTypes);
				TestEq(*this, TEXT("Same farm sites"), Context.FarmSites.Num(), WithVillageSites);
				TestEq(*this, TEXT("No villages recorded"), Context.Villages.Num(), 0);
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
