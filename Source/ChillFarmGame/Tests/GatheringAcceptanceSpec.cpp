// Acceptance spec for gathering (QWEN-191): one It per example that must hold, with exactly the
// numbers given. No world needed: FGathering is plain state, created by hand.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Gathering.h"

using namespace TileTestUtils;

namespace GatheringAcceptanceSpecPrivate
{
	// Tiles the examples use. Here and not in a local of Define: test bodies capture only this.
	const FIntPoint GatherBushTile(0, 0);
	const FIntPoint GatherSecondBushTile(1, 0);
	const FIntPoint GatherThirdBushTile(2, 0);
	const FIntPoint GatherPotTile(0, 1);
	const FIntPoint GatherEmptyTile(5, 5);
}

BEGIN_DEFINE_SPEC(FGatheringSpec, "ChillFarmGame.Resources.Gathering", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FGatheringSpec)

void FGatheringSpec::Define()
{
	using namespace GatheringAcceptanceSpecPrivate;

	Describe("Gathering", [this]()
	{
		It("bush added on day 1 gives 0 on day 2, 2 on day 3 and 0 on day 4", [this]()
		{
			FGathering Bushes;
			Bushes.AddBush(GatherBushTile, 1);
			TestEq(*this, TEXT("Day 2"), Bushes.PickBush(GatherBushTile, 2), 0);
			TestEq(*this, TEXT("Day 3"), Bushes.PickBush(GatherBushTile, 3), 2);
			TestEq(*this, TEXT("Day 4"), Bushes.PickBush(GatherBushTile, 4), 0);
		});

		It("bush added on day 1 gives 4 on day 4; another such bush gives 6 on day 5 or day 9", [this]()
		{
			FGathering Bushes;
			Bushes.AddBush(GatherBushTile, 1);
			TestEq(*this, TEXT("Day 4"), Bushes.PickBush(GatherBushTile, 4), 4);

			Bushes.AddBush(GatherSecondBushTile, 1);
			TestEq(*this, TEXT("Day 5"), Bushes.PickBush(GatherSecondBushTile, 5), 6);

			Bushes.AddBush(GatherThirdBushTile, 1);
			TestEq(*this, TEXT("Day 9"), Bushes.PickBush(GatherThirdBushTile, 9), 6);
		});

		It("3 taps give 6 on day 5, 0 again that day, and 20 on day 21 uncollected", [this]()
		{
			FGathering Sap;
			Sap.SetTaps(3, 1);
			TestEq(*this, TEXT("Day 5"), Sap.CollectSap(5), 6);
			TestEq(*this, TEXT("Again on day 5"), Sap.CollectSap(5), 0);

			FGathering Uncollected;
			Uncollected.SetTaps(3, 1);
			TestEq(*this, TEXT("Day 21 with no earlier collect"), Uncollected.CollectSap(21), 20);
		});

		It("pot with 3 bait set on day 1 gives 2 on day 3, 1 on day 6 and 0 on day 9", [this]()
		{
			FGathering Pots;
			Pots.SetPot(GatherPotTile, 3, 1);
			TestEq(*this, TEXT("Day 3"), Pots.CollectPot(GatherPotTile, 3), 2);
			TestEq(*this, TEXT("Day 6"), Pots.CollectPot(GatherPotTile, 6), 1);
			TestEq(*this, TEXT("Day 9"), Pots.CollectPot(GatherPotTile, 9), 0);
		});

		It("forage today: day 1 dry gives 6, day 57 after rain gives 10, day 85 dry gives 1", [this]()
		{
			const FGathering Foraging;
			TestEq(*this, TEXT("Day 1, dry"), Foraging.ForageToday(1, false), 6);
			TestEq(*this, TEXT("Day 57, after rain"), Foraging.ForageToday(57, true), 10);
			TestEq(*this, TEXT("Day 85, dry"), Foraging.ForageToday(85, false), 1);
		});

		It("a tile with no bush or pot gives 0", [this]()
		{
			FGathering Empty;
			TestEq(*this, TEXT("No bush"), Empty.PickBush(GatherEmptyTile, 5), 0);
			TestEq(*this, TEXT("No pot"), Empty.CollectPot(GatherEmptyTile, 5), 0);
		});

		It("save and load keep bushes, pots and the sap tank", [this]()
		{
			FGathering Played;
			Played.AddBush(GatherBushTile, 1);
			TestEq(*this, TEXT("Played day 3"), Played.PickBush(GatherBushTile, 3), 2);
			Played.SetPot(GatherPotTile, 3, 1);
			TestEq(*this, TEXT("Played pot day 3"), Played.CollectPot(GatherPotTile, 3), 2);
			Played.SetTaps(3, 1);

			FSavedGathering Save;
			Played.Capture(Save);

			FGathering Loaded;
			Loaded.Load(Save);

			TestEq(*this, TEXT("No crabs on the restart day"), Loaded.CollectPot(GatherPotTile, 3), 0);
			TestEq(*this, TEXT("Bush day 4 after load"), Loaded.PickBush(GatherBushTile, 4), 0);
			TestEq(*this, TEXT("Bush day 5 after load"), Loaded.PickBush(GatherBushTile, 5), 2);
			TestEq(*this, TEXT("Sap day 5 after load"), Loaded.CollectSap(5), 6);
			TestEq(*this, TEXT("Sap again on day 5 after load"), Loaded.CollectSap(5), 0);

			Loaded.Capture(Save);
			FGathering Restarted;
			Restarted.Load(Save);
			TestEq(*this, TEXT("One day after emptying the tank"), Restarted.CollectSap(6), 0);
			TestEq(*this, TEXT("Two days after emptying the tank"), Restarted.CollectSap(7), 3);
			TestEq(*this, TEXT("Pot day 6 after load"), Loaded.CollectPot(GatherPotTile, 6), 1);
			TestEq(*this, TEXT("Pot day 9 after load"), Loaded.CollectPot(GatherPotTile, 9), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
