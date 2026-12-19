// The worker must give the same map as the synchronous pipeline and publish nothing on cancellation.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmSaveSubsystem.h"
#include "RegionRules.h"
#include "TileGenerationRunner.h"
#include "Generation/TileGenerationPass.h"
#include "HAL/PlatformProcess.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FTileGenerationRunnerSpec, "ChillFarmGame.World.GenerationRunner", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileGenerationRunnerSpec)

void FTileGenerationRunnerSpec::Define()
{
	Describe("FTileGenerationRunner", [this]()
	{
		for (bool bWithResources : { false, true })
		{
			const FString Case = bWithResources ? TEXT("keeps resource placement and the original asset")
				: TEXT("gives the same tiles as RunPasses for seed 3");
			It(Case, [this, bWithResources]()
			{
				const auto Data = MakeTestWorldData();
				const auto Passes = MakeDefaultPasses(4);
				UResourceTypeData* Type = nullptr;
				if (bWithResources)
				{
					Type = NewObject<UResourceTypeData>();
					Type->Density.Add(EBiomeType::Plains, 0.8f);
					Type->Density.Add(EBiomeType::Forest, 0.8f);
					Passes.Resources->ResourceSet = NewObject<UResourceSet>();
					Passes.Resources->ResourceSet->Types.Add(Type);
				}
				const auto Layout = MakeLayout(64, 64);
				FTileGrid Whole(Layout);
				FTileGenerationContext Context(Whole, 3);
				Context.Biomes = Data.Biomes;
				Context.DefaultRuleSet = Data.DefaultRules;
				Context.FarmSiteSettings = MakeTestSiteSettings();
				if (!TestTrue(TEXT("RunPasses"), TileGeneration::RunPasses(Passes.List(), Context))) return;

				FTileGenerationRunner Runner(Layout, 3);
				const auto bStarted = Runner.Start(Passes.List(), Data.Biomes, Data.DefaultRules,
					Context.FarmSiteSettings, Context.ChosenFarmSite);
				if (!TestTrue(TEXT("Started"), bStarted)) return;

				// Editing the originals after dispatch cannot change this run.
				Passes.Terrain->WaterLevel = 1.f;
				Data.Biomes->BiomeData.Reset();
				if (Type) Type->Density.Reset();
				const auto Deadline = FPlatformTime::Seconds() + 10.0;
				while (!Runner.IsReady() && FPlatformTime::Seconds() < Deadline)
				{
					FPlatformProcess::SleepNoStats(0.001f);
				}
				const auto* Result = Runner.TakeResult();
				if (!TestNotNull(TEXT("Finished"), Result)) return;

				float Fraction;
				TestTrue(TEXT("No step left"), Runner.GetProgress(Fraction).IsNone());
				TestEqual(TEXT("All steps done"), Fraction, 1.f);
				const auto Expected = Whole.GetTiles();
				const auto Actual = Result->Grid.GetTiles();
				if (!TestEqual(TEXT("Tile count"), Actual.Num(), Expected.Num())) return;
				bool bSame = true;
				for (int32 Index = 0; Index < Expected.Num(); ++Index) bSame &= Actual[Index] == Expected[Index];
				TestTrue(TEXT("Same tiles"), bSame);
				TestEqual(TEXT("Same farm sites"), Result->FarmSites.Num(), Context.FarmSites.Num());
				if (bWithResources)
				{
					TestFalse(TEXT("Placed resources"), Context.Resources.IsEmpty());
					const auto& Placed = Result->Resources;
					if (!TestEqual(TEXT("Count"), Placed.Num(), Context.Resources.Num())) return;
					bool bMatch = true;
					for (int32 Index = 0; Index < Placed.Num(); ++Index)
					{
						bMatch &= Placed[Index].Type.Get() == Type;
						bMatch &= Placed[Index].Tile == Context.Resources[Index].Tile;
						bMatch &= Placed[Index].Seed == Context.Resources[Index].Seed;
					}
					TestTrue(TEXT("Same resources"), bMatch);
				}
				TestNull(TEXT("Only one result"), Runner.TakeResult());
			});
		}

		// Saves depend on the map a seed gives. This is the whole pipeline a game runs, regions and
		// villages included, against the map it gave before generation was last touched for speed.
		It("keeps the regional map of seed 5, on the worker and off it", [this]()
		{
			constexpr uint32 ExpectedHash = 0x7037c822;
			const auto Data = MakeTestWorldData();
			auto Passes = MakeDefaultPasses(8, true);
			auto* Type = NewObject<UResourceTypeData>();
			// The id seeds the placement. Without one it is the object's name, which counts up with every spec run.
			Type->Id = TEXT("ResourceTypeData_2");
			Type->Density.Add(EBiomeType::Plains, 0.3f);
			Type->Density.Add(EBiomeType::Forest, 0.5f);
			Passes.Resources->ResourceSet = NewObject<UResourceSet>();
			Passes.Resources->ResourceSet->Types.Add(Type);
			auto* Regions = NewObject<URegionLayoutPass>();
			Regions->Profiles = RegionRules::BuiltInProfiles();
			TArray<const UTileGenerationPass*> List{ Regions };
			List.Append(Passes.List());

			const auto Layout = MakeLayout(512, 512);
			FTileGrid Whole(Layout);
			FTileGenerationContext Context(Whole, 5);
			Context.Biomes = Data.Biomes;
			Context.DefaultRuleSet = Data.DefaultRules;
			Context.FarmSiteSettings = MakeTestSiteSettings();
			if (!TestTrue(TEXT("RunPasses"), TileGeneration::RunPasses(List, Context))) return;

			// Recording every change runs the passes on one core.
			FTileGrid Recorded(Layout);
			FTileGenerationContext Recording(Recorded, 5);
			Recording.Biomes = Data.Biomes;
			Recording.DefaultRuleSet = Data.DefaultRules;
			Recording.FarmSiteSettings = MakeTestSiteSettings();
			int32 NumChanges = 0;
			Recording.OnChange = [&NumChanges](const FTileChange&) { ++NumChanges; };
			if (!TestTrue(TEXT("RunPasses on one core"), TileGeneration::RunPasses(List, Recording))) return;
			TestTrue(TEXT("Changes recorded"), NumChanges > Layout.NumTiles());
			TestEq(*this, TEXT("Map on one core"), UFarmSaveSubsystem::HashTiles(Recorded.GetTiles()), ExpectedHash);

			FTileGenerationRunner Runner(Layout, 5);
			const auto bStarted = Runner.Start(List, Data.Biomes, Data.DefaultRules, MakeTestSiteSettings(), FIntPoint::NoneValue);
			if (!TestTrue(TEXT("Started"), bStarted)) return;
			const auto Deadline = FPlatformTime::Seconds() + 60.0;
			while (!Runner.IsReady() && FPlatformTime::Seconds() < Deadline) FPlatformProcess::SleepNoStats(0.001f);
			const auto* Result = Runner.TakeResult();
			if (!TestNotNull(TEXT("Finished"), Result)) return;

			TSet<ERegionId> Used;
			for (const auto& Pair : Context.Regions.Tiles) Used.Add(Pair.Primary);
			AddInfo(FString::Printf(TEXT("%d regions, %d rivers, %d villages, %d resources, map %08x"), Used.Num(),
				Context.Rivers.Num(), Context.Villages.Num(), Context.Resources.Num(), UFarmSaveSubsystem::HashTiles(Whole.GetTiles())));
			TestTrue(TEXT("More than the meadow"), Used.Num() > 1);
			TestFalse(TEXT("Placed resources"), Context.Resources.IsEmpty());

			TestEq(*this, TEXT("Map without the worker"), UFarmSaveSubsystem::HashTiles(Whole.GetTiles()), ExpectedHash);
			TestEq(*this, TEXT("Map from the worker"), UFarmSaveSubsystem::HashTiles(Result->Grid.GetTiles()), ExpectedHash);
			TestEq(*this, TEXT("Chosen farm"), Result->ChosenFarmSite, Context.ChosenFarmSite);
			TestTrue(TEXT("Same villages"), Result->Villages == Context.Villages);
			if (!TestEqual(TEXT("Resource count"), Result->Resources.Num(), Context.Resources.Num())) return;
			auto bMatch = true;
			for (int32 Index = 0; Index < Context.Resources.Num(); ++Index)
			{
				bMatch &= Result->Resources[Index].Tile == Context.Resources[Index].Tile;
				bMatch &= Result->Resources[Index].Seed == Context.Resources[Index].Seed;
			}
			TestTrue(TEXT("Same resources"), bMatch);
		});

		It("discards the result when cancelled during generation", [this]()
		{
			const auto Data = MakeTestWorldData();
			const auto Passes = MakeDefaultPasses(4);
			FTileGenerationRunner Runner(MakeLayout(128, 128), 3);
			const auto bStarted = Runner.Start(Passes.List(), Data.Biomes, Data.DefaultRules,
				MakeTestSiteSettings(), FIntPoint::NoneValue);
			if (!TestTrue(TEXT("Started"), bStarted)) return;
			Runner.Cancel();
			TestTrue(TEXT("Worker stopped"), Runner.IsReady());
			TestNull(TEXT("Nothing to publish"), Runner.TakeResult());
		});

		It("can drop the owner immediately after dispatch", [this]()
		{
			const auto Data = MakeTestWorldData();
			const auto Passes = MakeDefaultPasses(4);
			auto Owner = MakeUnique<FTileGenerationRunner>(MakeLayout(128, 128), 3);
			const auto bStarted = Owner->Start(Passes.List(), Data.Biomes, Data.DefaultRules,
				MakeTestSiteSettings(), FIntPoint::NoneValue);
			if (!TestTrue(TEXT("Started"), bStarted)) return;
			Owner.Reset();
		});
	});
}

#endif
