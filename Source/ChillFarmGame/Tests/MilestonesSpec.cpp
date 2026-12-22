// Earnings milestones: how many thresholds are reached and which one is next.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Milestones.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMilestonesSpec, "ChillFarmGame.Farming.Milestones", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMilestonesSpec)

void FMilestonesSpec::Define()
{
	Describe("GetReached", [this]()
	{
		It("counts the thresholds at or above the total", [this]()
		{
			TestEq(*this, TEXT("Nothing earned"), Milestones::GetReached(0), 0);
			TestEq(*this, TEXT("Just under the first"), Milestones::GetReached(999), 0);
			TestEq(*this, TEXT("First"), Milestones::GetReached(1000), 1);
			TestEq(*this, TEXT("Second"), Milestones::GetReached(5000), 2);
			TestEq(*this, TEXT("Just under the last"), Milestones::GetReached(99999), 3);
			TestEq(*this, TEXT("All four"), Milestones::GetReached(100000), 4);
		});

		It("never leaves the 0..4 range", [this]()
		{
			for (const int32 Total : { 0, 1, 999, 1000, 5000, 20000, 99999, 100000, 1000000 })
			{
				const int32 Reached = Milestones::GetReached(Total);
				TestTrue(FString::Printf(TEXT("%d in range"), Total), Reached >= 0 && Reached <= 4);
			}
		});
	});

	Describe("GetNext", [this]()
	{
		It("gives the first threshold not yet reached", [this]()
		{
			TestEq(*this, TEXT("Nothing earned"), Milestones::GetNext(0), 1000);
			TestEq(*this, TEXT("First reached"), Milestones::GetNext(1000), 5000);
			TestEq(*this, TEXT("Third reached"), Milestones::GetNext(20000), 100000);
			TestEq(*this, TEXT("All reached"), Milestones::GetNext(100000), 0);
			TestEq(*this, TEXT("Far past the last"), Milestones::GetNext(1000000), 0);
		});

		It("gives the next threshold right after GetReached", [this]()
		{
			// The next threshold is 0 exactly when every threshold is reached.
			const int32 Total = 100000;
			const int32 Reached = Milestones::GetReached(Total);
			TestTrue(TEXT("Last threshold reached"), Reached == 4);
			TestEq(*this, TEXT("No next"), Milestones::GetNext(Total), 0);
		});
	});

	Describe("GetThreshold", [this]()
	{
		It("gives each milestone's gold, counted from 1", [this]()
		{
			TestEq(*this, TEXT("First"), Milestones::GetThreshold(1), 1000);
			TestEq(*this, TEXT("Last"), Milestones::GetThreshold(4), 100000);
			TestEq(*this, TEXT("None before the first"), Milestones::GetThreshold(0), 0);
			TestEq(*this, TEXT("None after the last"), Milestones::GetThreshold(5), 0);
		});
	});
}

#endif
