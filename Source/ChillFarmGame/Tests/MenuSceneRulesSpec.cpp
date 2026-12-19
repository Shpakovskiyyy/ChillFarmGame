// Which background scene the main menu shows.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MenuSceneRules.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMenuSceneRulesSpec, "ChillFarmGame.UI.MenuScene", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMenuSceneRulesSpec)

void FMenuSceneRulesSpec::Define()
{
	Describe("PickScene", [this]()
	{
		It("has nothing to pick without scenes", [this]()
		{
			TestEqual(TEXT("No scenes"), MenuSceneRules::PickScene(0, 5, INDEX_NONE), static_cast<int32>(INDEX_NONE));
		});

		It("picks the only scene even if it was the last one", [this]()
		{
			TestEqual(TEXT("One scene"), MenuSceneRules::PickScene(1, 5, 0), 0);
		});

		It("gives the same scene for the same seed", [this]()
		{
			TestEqual(TEXT("Same seed"), MenuSceneRules::PickScene(5, 42, 2), MenuSceneRules::PickScene(5, 42, 2));
		});

		It("never repeats the last scene", [this]()
		{
			for (int32 Seed = 0; Seed < 300; ++Seed)
			{
				const auto Pick = MenuSceneRules::PickScene(3, Seed, 1);
				if (Pick == 1 || Pick < 0 || Pick > 2) { AddError(FString::Printf(TEXT("Seed %d picked %d"), Seed, Pick)); return; }
			}
		});

		It("can reach every other scene", [this]()
		{
			TSet<int32> Seen;
			for (int32 Seed = 0; Seed < 300; ++Seed) Seen.Add(MenuSceneRules::PickScene(3, Seed, 1));
			TestTrue(TEXT("Scene 0"), Seen.Contains(0));
			TestTrue(TEXT("Scene 2"), Seen.Contains(2));
		});

		It("can reach every scene when none was shown yet", [this]()
		{
			TSet<int32> Seen;
			for (int32 Seed = 0; Seed < 300; ++Seed) Seen.Add(MenuSceneRules::PickScene(3, Seed, INDEX_NONE));
			TestEqual(TEXT("All three"), Seen.Num(), 3);
		});
	});
}

#endif
