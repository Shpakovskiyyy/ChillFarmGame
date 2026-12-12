// Running the generation passes one at a time gives the same map as running them all at once.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationPasses.h"

using namespace TileTestUtils;

namespace TilePassRunSpecPrivate
{
	// Gives a context what the default test passes need.
	void SetUpRunContext(FTileGenerationContext& OutContext, const FTestWorldData& InData)
	{
		OutContext.Biomes = InData.Biomes;
		OutContext.DefaultRuleSet = InData.DefaultRules;
		OutContext.FarmSiteSettings = MakeTestSiteSettings();
	}
}

using namespace TilePassRunSpecPrivate;

BEGIN_DEFINE_SPEC(FTilePassRunSpec, "ChillFarmGame.World.PassRun", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTilePassRunSpec)

void FTilePassRunSpec::Define()
{
	Describe("FTilePassRun", [this]()
	{
		It("counts only the passes that will run", [this]()
		{
			auto* Disabled = NewObject<UTerrainNoisePass>();
			Disabled->bEnabled = false;
			const UTileGenerationPass* Passes[] = { nullptr, Disabled, NewObject<ULevelConstraintPass>() };

			FTileGrid Grid(MakeLayout(2, 2));
			FTileGenerationContext Context(Grid, 1);
			FTilePassRun Run(Passes, Context);

			TestTrue(TEXT("Valid"), Run.IsValid());
			TestEqual(TEXT("Steps"), Run.GetNumSteps(), 1);
			TestEqual(TEXT("Done"), Run.GetNumDone(), 0);
			TestFalse(TEXT("Not done"), Run.IsDone());
			TestTrue(TEXT("Next step"), Run.GetNextStepName() == Passes[2]->GetStepName());

			TestTrue(TEXT("Ran"), Run.RunNext());
			TestEqual(TEXT("Done after"), Run.GetNumDone(), 1);
			TestTrue(TEXT("Is done"), Run.IsDone());
			TestTrue(TEXT("No next step"), Run.GetNextStepName().IsNone());
			TestFalse(TEXT("Nothing left"), Run.RunNext());
			TestEqual(TEXT("Done stays"), Run.GetNumDone(), 1);
		});

		It("gives the same map one pass at a time", [this]()
		{
			const FTestWorldData Data = MakeTestWorldData();
			const FDefaultPasses Passes = MakeDefaultPasses(4);

			FTileGrid Whole(MakeLayout(64, 64));
			FTileGenerationContext WholeContext(Whole, 3);
			SetUpRunContext(WholeContext, Data);
			TestTrue(TEXT("RunPasses"), TileGeneration::RunPasses(Passes.List(), WholeContext));

			FTileGrid Stepped(MakeLayout(64, 64));
			FTileGenerationContext SteppedContext(Stepped, 3);
			SetUpRunContext(SteppedContext, Data);
			FTilePassRun Run(Passes.List(), SteppedContext);
			TestEqual(TEXT("Steps"), Run.GetNumSteps(), 14);

			int32 Count = 0;
			while (!Run.IsDone())
			{
				TestEqual(TEXT("Done so far"), Run.GetNumDone(), Count);
				if (!TestTrue(TEXT("Ran"), Run.RunNext())) return;
				TestTrue(TEXT("Step cleared"), SteppedContext.CurrentStep.IsNone());
				++Count;
			}
			TestEqual(TEXT("All ran"), Count, 14);

			bool bSame = true;
			for (int32 Index = 0; Index < Whole.GetTiles().Num(); ++Index) bSame &= Whole.GetTiles()[Index] == Stepped.GetTiles()[Index];
			TestTrue(TEXT("Same tiles"), bSame);
			TestEqual(TEXT("Same farm sites"), SteppedContext.FarmSites.Num(), WholeContext.FarmSites.Num());
		});

		It("runs nothing when a pass is not set up", [this]()
		{
			AddExpectedError(TEXT("cannot run"), EAutomationExpectedErrorFlags::Contains, 1);

			const UTileGenerationPass* Passes[] = { NewObject<UTerrainNoisePass>(), NewObject<UBiomeAssignmentPass>() };

			FTileGrid Grid(MakeLayout(8, 8));
			FTileGenerationContext Context(Grid, 1); // no biome set
			FTilePassRun Run(Passes, Context);

			TestFalse(TEXT("Not valid"), Run.IsValid());
			TestEqual(TEXT("Steps"), Run.GetNumSteps(), 0);
			TestTrue(TEXT("Done"), Run.IsDone());
			TestFalse(TEXT("Nothing runs"), Run.RunNext());

			bool bUntouched = true;
			for (const FTileData& Tile : Grid.GetTiles()) bUntouched &= Tile == FTileData();
			TestTrue(TEXT("Grid untouched"), bUntouched);
		});
	});
}

#endif
