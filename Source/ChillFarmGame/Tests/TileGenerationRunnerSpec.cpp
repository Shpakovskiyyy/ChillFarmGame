// The worker must give the same map as the synchronous pipeline and publish nothing on cancellation.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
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
