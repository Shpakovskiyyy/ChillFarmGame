// Terrain report: generates maps with the game's real pipeline and data for a range of seeds and
// settings, and writes their terrain numbers (TileTerrainStats) as a table. Not a check: it is how the
// generation settings are tuned. Run "ChillFarmGame.Reports.TerrainStats" from the Session Frontend
// or the command line; the table is in the log and in Saved/Reports/TerrainStats.md.
//
// The farm site check ("ChillFarmGame.Checks.FarmSites") is the one part that is a check: every seed
// of the game's pipeline must leave the player enough good farm sites to choose from.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileTerrainStats.h"
#include "TileWorldGenerator.h"
#include "BiomeTypeDataSet.h"
#include "TilesGenerationRuleSet.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationPasses.h"

#include "TileFarmSites.h"
#include "ResourceType.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"


namespace TerrainReportPrivate
{
	const TCHAR* BiomeSetPath = TEXT("/Game/ChillFarmGame/GenerationTest/DA_BiomesSet.DA_BiomesSet");
	const TCHAR* DefaultRulesPath = TEXT("/Game/ChillFarmGame/GenerationTest/TileGenerationRules/DA_Tiles_GenerationRules_Default.DA_Tiles_GenerationRules_Default");

	// Optional: without it the Resources pass places nothing and the report counts 0 resources.
	const TCHAR* ResourceSetPath = TEXT("/Game/ChillFarmGame/GenerationTest/DA_ResourceSet.DA_ResourceSet");

	constexpr int32 ReportNumSeeds = 12;
	constexpr int32 ReportPlotSize = 12;

	// One table per variant: the default pipeline with a few settings changed. A value below 0 keeps
	// the pipeline's default.
	struct FReportVariant
	{
		const TCHAR* Label;
		float LevelStep;
		float MinLakeDepth;
	};
	const FReportVariant ReportVariants[] = {
		{ TEXT("Defaults"),          -1.f,  -1.f },
		{ TEXT("LevelStep 0.10"),    0.10f, -1.f },
		{ TEXT("LevelStep 0.20"),    0.20f, -1.f },
		{ TEXT("Lake depth 0.01"),   -1.f,  0.01f },
		{ TEXT("Lake depth 0.005"),  -1.f,  0.005f },
	};

	// Changes counted by the step and reason that made them.
	struct FReportRow
	{
		int32 Seed = 0;
		FTileTerrainStats Stats;
		float Ramps = 0.f;
		float LakeTiles = 0.f;
		float RiverTiles = 0.f;
		float RoadTiles = 0.f;
		float Sites = 0.f;
		float GoodSites = 0.f;
		float BestScore = 0.f;
		float Resources = 0.f;

		// For the site map picture only.
		TArray<FTileResource> PlacedResources;
	};

	FString FormatRow(const FString& InLabel, const FTileTerrainStats& Stats, const FReportRow& InCounts)
	{
		return FString::Printf(TEXT("| %s | %.0f%% | %.0f%% | %d | %d | %d | %d | %d | %.1f | %.1f | %.0f | %.0f | %.0f | %.0f | %.0f | %.0f | %.0f |"),
			*InLabel, Stats.FlatShare() * 100.f, Stats.RaisedShare() * 100.f, Stats.CliffEdges, Stats.FlatAreas,
			Stats.FarmSites, Stats.FarmPlots, Stats.LargestFlatSquare, Stats.MeanEdgeDistance,
			InCounts.Ramps, InCounts.LakeTiles, InCounts.RiverTiles, InCounts.RoadTiles, InCounts.Sites, InCounts.GoodSites, InCounts.BestScore, InCounts.Resources);
	}

	const TCHAR* ReportTableHeader =
		TEXT("| | Flat | Raised | Cliff edges | Flat areas | Flat areas holding a plot | Farm plots | Largest flat square | Mean edge distance | Ramps | Lake tiles | River tiles | Road tiles | Scored sites | Good sites | Best score | Resources |\n")
		TEXT("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|");

	// Runs the pipeline for one seed with the GenerationTest data and the generator's farm site settings.
	bool GenerateForReport(const FTileGridLayout& InLayout, int32 InSeed, TConstArrayView<const UTileGenerationPass*> InPasses,
		const UBiomeTypeDataSet* InBiomes, UTilesGenerationRuleSet* InDefaultRules, FTileGrid& OutGrid, FReportRow& OutRow)
	{
		OutGrid = FTileGrid(InLayout);
		FTileGenerationContext Context(OutGrid, InSeed);
		Context.Biomes = InBiomes;
		Context.DefaultRuleSet = InDefaultRules;
		Context.FarmSiteSettings = GetDefault<ATileWorldGenerator>()->GetFarmSiteSettings();

		OutRow.Seed = InSeed;
		Context.OnChange = [&OutRow](const FTileChange& Change)
		{
			if (Change.Context.Step == FName(TEXT("Ramps"))) ++OutRow.Ramps;
			if (Change.Context.Step == FName(TEXT("Roads"))) ++OutRow.RoadTiles;
			if (Change.Context.Reason == FName(TEXT("Fills a basin"))) ++OutRow.LakeTiles;
			if (Change.Context.Reason == FName(TEXT("River"))) ++OutRow.RiverTiles;
		};

		if (!TileGeneration::RunPasses(InPasses, Context)) return false;

		OutRow.Sites = Context.FarmSites.Num();
		for (const FTileFarmSite& Site : Context.FarmSites) OutRow.GoodSites += Site.IsGood(Context.FarmSiteSettings) ? 1 : 0;
		OutRow.BestScore = Context.FarmSites.IsEmpty() ? 0 : Context.FarmSites[0].Score;
		OutRow.Resources = Context.Resources.Num();
		OutRow.PlacedResources = MoveTemp(Context.Resources);
		return true;
	}

	// A top-down picture of a generated map: tile colours shaded by level, roads dark, farm sites
	// outlined from red (poor) to green (good), resources as dots in their placeholder colour.
	// Saved/Reports/FarmSites_Seed<N>.png, one pixel per tile.
	void WriteSiteMapImage(const FTileGrid& InGrid, int32 InSeed, TConstArrayView<FTileResource> InResources)
	{
		const FTileGridLayout& Layout = InGrid.GetLayout();
		const FFarmSiteSettings& Settings = GetDefault<ATileWorldGenerator>()->GetFarmSiteSettings();
		const FTileFarmSiteMap Sites = TileFarmSites::FindSites(InGrid, Settings);

		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Layout.NumTiles());
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			const FTileData& Tile = InGrid.GetTiles()[Index];
			FColor Base;
			switch (Tile.Type)
			{
				case ETileType::Grass:    Base = FColor(128, 168, 84); break;
				case ETileType::Dirt:     Base = FColor(168, 106, 66); break;
				case ETileType::Sand:     Base = FColor(228, 200, 146); break;
				case ETileType::Rock:     Base = FColor(156, 146, 132); break;
				case ETileType::Water:    Base = FColor(72, 158, 168); break;
				case ETileType::Farmland: Base = FColor(122, 80, 54); break;
				case ETileType::Road:     Base = FColor(70, 45, 30); break;
				default:                  Base = FColor::Black; break;
			}
			const float Shade = Tile.Type == ETileType::Road ? 1.f : FMath::Clamp(0.7f + 0.08f * Tile.Height + (Tile.IsSlope() ? 0.04f : 0.f), 0.f, 1.2f);
			Pixels[Index] = FColor(FMath::Min(255, FMath::RoundToInt32(Base.R * Shade)), FMath::Min(255, FMath::RoundToInt32(Base.G * Shade)), FMath::Min(255, FMath::RoundToInt32(Base.B * Shade)));
		}

		// Darkened, so a tree reads against grass of a similar green.
		for (const FTileResource& Resource : InResources)
		{
			if (Resource.Type) Pixels[Layout.ToIndex(Resource.Tile)] = (Resource.Type->PlaceholderColor * 0.6f).ToFColor(true);
		}

		for (const FTileFarmSite& Site : Sites.Sites)
		{
			const FColor Color = FLinearColor::LerpUsingHSV(FLinearColor(0.9f, 0.1f, 0.05f), FLinearColor(0.1f, 0.85f, 0.2f), Site.Score / 100.f).ToFColor(true);
			const int32 Thickness = Site.IsGood(Settings) ? 2 : 1;
			for (int32 Y = Site.Min.Y; Y <= Site.GetMax().Y; ++Y)
			{
				for (int32 X = Site.Min.X; X <= Site.GetMax().X; ++X)
				{
					const bool bBorder = X - Site.Min.X < Thickness || Site.GetMax().X - X < Thickness || Y - Site.Min.Y < Thickness || Site.GetMax().Y - Y < Thickness;
					if (bBorder) Pixels[Layout.ToIndex(FIntPoint(X, Y))] = Color;
				}
			}
		}

		const FString Path = FPaths::ProjectSavedDir() / TEXT("Reports") / FString::Printf(TEXT("FarmSites_Seed%d.png"), InSeed);
		FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Layout.Size.X, Layout.Size.Y));
	}

	// A private copy of the generator's pipeline, so settings can change without touching the defaults.
	// The Resources pass gets the GenerationTest resource set when there is one.
	TArray<const UTileGenerationPass*> CopyPipeline(TFunctionRef<void(UTileGenerationPass*)> InChange)
	{
		UResourceSet* Resources = LoadObject<UResourceSet>(nullptr, ResourceSetPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		TArray<const UTileGenerationPass*> Copies;
		for (const UTileGenerationPass* Pass : GetDefault<ATileWorldGenerator>()->GetPasses())
		{
			if (!Pass) continue;
			auto* Copy = DuplicateObject<UTileGenerationPass>(Pass, GetTransientPackage());
			if (auto* ResourcePass = Cast<UResourcePass>(Copy); ResourcePass && !ResourcePass->ResourceSet) ResourcePass->ResourceSet = Resources;
			InChange(Copy);
			Copies.Add(Copy);
		}
		return Copies;
	}
}

using namespace TerrainReportPrivate;


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainReport, "ChillFarmGame.Reports.TerrainStats", TileTestUtils::SpecFlags)

bool FTerrainReport::RunTest(const FString& Parameters)
{
	const auto* Biomes = LoadObject<UBiomeTypeDataSet>(nullptr, BiomeSetPath);
	auto* DefaultRules = LoadObject<UTilesGenerationRuleSet>(nullptr, DefaultRulesPath);
	if (!Biomes || !DefaultRules)
	{
		AddError(TEXT("Could not load the biome set or the default rule set of GenerationTest"));
		return false;
	}

	const auto* Generator = GetDefault<ATileWorldGenerator>();
	const FTileGridLayout Layout = Generator->MakeLayout();

	FString Report = FString::Printf(TEXT("# Terrain report\n\n%d x %d tiles, seeds 1..%d, farm site = flat area holding a %d x %d plot. ")
		TEXT("The game's default pipeline and the GenerationTest biome data, with the settings named in each table changed.\n"),
		Layout.Size.X, Layout.Size.Y, ReportNumSeeds, ReportPlotSize, ReportPlotSize);
	FString Summary = FString::Printf(TEXT("\n## Averages per variant\n\n%s\n"), ReportTableHeader);

	for (const FReportVariant& Variant : ReportVariants)
	{
		const TArray<const UTileGenerationPass*> PassList = CopyPipeline([&Variant](UTileGenerationPass* Copy)
		{
			if (auto* Elevation = Cast<UElevationPass>(Copy); Elevation && Variant.LevelStep > 0.f) Elevation->LevelStep = Variant.LevelStep;
			if (auto* Water = Cast<ULakesAndRiversPass>(Copy); Water && Variant.MinLakeDepth > 0.f) Water->MinLakeDepth = Variant.MinLakeDepth;
		});

		TArray<FReportRow> Rows;
		Rows.Reserve(ReportNumSeeds);
		for (int32 Seed = 1; Seed <= ReportNumSeeds; ++Seed)
		{
			FTileGrid Grid;
			FReportRow& Row = Rows.AddDefaulted_GetRef();
			if (!GenerateForReport(Layout, Seed, PassList, Biomes, DefaultRules, Grid, Row))
			{
				AddError(FString::Printf(TEXT("Generation failed for seed %d"), Seed));
				return false;
			}
			Row.Stats = TileTerrainStats::Compute(Grid, ReportPlotSize);
		}

		Report += FString::Printf(TEXT("\n## %s\n\n%s\n"), Variant.Label, ReportTableHeader);
		FTileTerrainStats Sum;
		FReportRow Counts;
		int32 FewestSites = MAX_int32;
		int32 FewestPlots = MAX_int32;
		for (const FReportRow& Row : Rows)
		{
			Report += FormatRow(FString::Printf(TEXT("Seed %d"), Row.Seed), Row.Stats, Row) + TEXT("\n");
			Sum.LandTiles += Row.Stats.LandTiles;
			Sum.FlatTiles += Row.Stats.FlatTiles;
			Sum.RaisedTiles += Row.Stats.RaisedTiles;
			Sum.CliffEdges += Row.Stats.CliffEdges;
			Sum.FlatAreas += Row.Stats.FlatAreas;
			Sum.FarmSites += Row.Stats.FarmSites;
			Sum.FarmPlots += Row.Stats.FarmPlots;
			Sum.LargestFlatSquare += Row.Stats.LargestFlatSquare;
			Sum.MeanEdgeDistance += Row.Stats.MeanEdgeDistance;
			Counts.Ramps += Row.Ramps / ReportNumSeeds;
			Counts.LakeTiles += Row.LakeTiles / ReportNumSeeds;
			Counts.RiverTiles += Row.RiverTiles / ReportNumSeeds;
			Counts.RoadTiles += Row.RoadTiles / ReportNumSeeds;
			Counts.Sites += Row.Sites / ReportNumSeeds;
			Counts.GoodSites += Row.GoodSites / ReportNumSeeds;
			Counts.BestScore += Row.BestScore / ReportNumSeeds;
			Counts.Resources += Row.Resources / ReportNumSeeds;
			FewestSites = FMath::Min(FewestSites, FMath::RoundToInt32(Row.GoodSites));
			FewestPlots = FMath::Min(FewestPlots, Row.Stats.FarmPlots);
		}

		// Averages: the shares come from the summed tiles, the rest is a plain mean over the seeds.
		FTileTerrainStats Mean = Sum;
		Mean.CliffEdges = FMath::RoundToInt32(static_cast<float>(Sum.CliffEdges) / ReportNumSeeds);
		Mean.FlatAreas = FMath::RoundToInt32(static_cast<float>(Sum.FlatAreas) / ReportNumSeeds);
		Mean.FarmSites = FMath::RoundToInt32(static_cast<float>(Sum.FarmSites) / ReportNumSeeds);
		Mean.FarmPlots = FMath::RoundToInt32(static_cast<float>(Sum.FarmPlots) / ReportNumSeeds);
		Mean.LargestFlatSquare = FMath::RoundToInt32(static_cast<float>(Sum.LargestFlatSquare) / ReportNumSeeds);
		Mean.MeanEdgeDistance = Sum.MeanEdgeDistance / ReportNumSeeds;
		Summary += FormatRow(FString::Printf(TEXT("%s (fewest: %d good sites, %d plots)"), Variant.Label, FewestSites, FewestPlots), Mean, Counts) + TEXT("\n");
	}

	Report += Summary;

	const FString Path = FPaths::ProjectSavedDir() / TEXT("Reports") / TEXT("TerrainStats.md");
	FFileHelper::SaveStringToFile(Report, *Path);

	TArray<FString> Lines;
	Report.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines) AddInfo(Line);
	AddInfo(FString::Printf(TEXT("Written to %s"), *FPaths::ConvertRelativePathToFull(Path)));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarmSiteCheck, "ChillFarmGame.Checks.FarmSites", TileTestUtils::SpecFlags)

bool FFarmSiteCheck::RunTest(const FString& Parameters)
{
	const auto* Biomes = LoadObject<UBiomeTypeDataSet>(nullptr, BiomeSetPath);
	auto* DefaultRules = LoadObject<UTilesGenerationRuleSet>(nullptr, DefaultRulesPath);
	if (!Biomes || !DefaultRules)
	{
		AddError(TEXT("Could not load the biome set or the default rule set of GenerationTest"));
		return false;
	}

	const auto* Generator = GetDefault<ATileWorldGenerator>();
	const FTileGridLayout Layout = Generator->MakeLayout();
	const TArray<const UTileGenerationPass*> PassList = CopyPipeline([](UTileGenerationPass*) {});

	int32 MinGoodSites = 0;
	for (const UTileGenerationPass* Pass : PassList)
	{
		if (const auto* Sites = Cast<UFarmSitePass>(Pass)) MinGoodSites = Sites->MinGoodSites;
	}

	// Every seed of the real map size must leave the player a real choice.
	for (int32 Seed = 1; Seed <= ReportNumSeeds; ++Seed)
	{
		FTileGrid Grid;
		FReportRow Row;
		const double Start = FPlatformTime::Seconds();
		if (!GenerateForReport(Layout, Seed, PassList, Biomes, DefaultRules, Grid, Row))
		{
			AddError(FString::Printf(TEXT("Generation failed for seed %d"), Seed));
			continue;
		}

		if (Seed <= 2) WriteSiteMapImage(Grid, Seed, Row.PlacedResources);

		const int32 Good = FMath::RoundToInt32(Row.GoodSites);
		AddInfo(FString::Printf(TEXT("Seed %d (%d x %d): %d good of %.0f sites, best score %.0f, %.0f road tiles, %.0f resources, %.2f s"),
			Seed, Layout.Size.X, Layout.Size.Y, Good, Row.Sites, Row.BestScore, Row.RoadTiles, Row.Resources, FPlatformTime::Seconds() - Start));
		TestTrue(FString::Printf(TEXT("Seed %d has at least %d good farm sites (has %d)"), Seed, MinGoodSites, Good), Good >= MinGoodSites);
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterBelowBanksCheck, "ChillFarmGame.Checks.WaterBelowBanks", TileTestUtils::SpecFlags)

bool FWaterBelowBanksCheck::RunTest(const FString& Parameters)
{
	const auto* Biomes = LoadObject<UBiomeTypeDataSet>(nullptr, BiomeSetPath);
	auto* DefaultRules = LoadObject<UTilesGenerationRuleSet>(nullptr, DefaultRulesPath);
	if (!Biomes || !DefaultRules)
	{
		AddError(TEXT("Could not load the biome set or the default rule set of GenerationTest"));
		return false;
	}

	const FTileGridLayout Layout = GetDefault<ATileWorldGenerator>()->MakeLayout();
	const TArray<const UTileGenerationPass*> PassList = CopyPipeline([](UTileGenerationPass*) {});

	// Water is never above the land beside it: no tile of land next to water has a lower level than the water.
	for (int32 Seed = 1; Seed <= ReportNumSeeds; ++Seed)
	{
		FTileGrid Grid(Layout);
		FTileGenerationContext Context(Grid, Seed);
		Context.Biomes = Biomes;
		Context.DefaultRuleSet = DefaultRules;
		Context.FarmSiteSettings = GetDefault<ATileWorldGenerator>()->GetFarmSiteSettings();

		// The step that last changed each tile's height, to say which pass broke the rule.
		TArray<FName> HeightStep;
		HeightStep.Init(NAME_None, Layout.NumTiles());
		Context.OnChange = [&HeightStep, &Layout](const FTileChange& Change)
		{
			if (EnumHasAnyFlags(Change.ChangedFields, ETileField::Height)) HeightStep[Layout.ToIndex(Change.Coordinates)] = Change.Context.Step;
		};
		if (!TileGeneration::RunPasses(PassList, Context))
		{
			AddError(FString::Printf(TEXT("Generation failed for seed %d"), Seed));
			continue;
		}

		int32 Broken = 0;
		TMap<FName, int32> ByStep;
		FString Examples;
		for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
		{
			const FTileData& Water = Grid.GetTiles()[Index];
			if (!Water.IsWater()) continue;
			const FIntPoint Tile = Layout.ToTile(Index);
			for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
			{
				const FTileData* Land = Grid.FindTile(Tile + Offset);
				if (!Land || Land->IsWater() || !Land->IsGenerated() || Land->Height >= Water.Height) continue;
				++Broken;
				++ByStep.FindOrAdd(HeightStep[Layout.ToIndex(Tile + Offset)]);
				if (Broken <= 3)
				{
					Examples += FString::Printf(TEXT(" water (%d, %d) level %d beside land (%d, %d) level %d (set by %s, water by %s);"),
						Tile.X, Tile.Y, Water.Height, Tile.X + Offset.X, Tile.Y + Offset.Y, Land->Height,
						*HeightStep[Layout.ToIndex(Tile + Offset)].ToString(), *HeightStep[Index].ToString());
				}
			}
		}

		FString Steps;
		for (const TPair<FName, int32>& Pair : ByStep) Steps += FString::Printf(TEXT(" %s %d"), *Pair.Key.ToString(), Pair.Value);
		AddInfo(FString::Printf(TEXT("Seed %d: %d water edges above their land (land last set by:%s)%s"), Seed, Broken, *Steps, *Examples));
		TestEqual(FString::Printf(TEXT("Seed %d: water edges above their land"), Seed), Broken, 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
