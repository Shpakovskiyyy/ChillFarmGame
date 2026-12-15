// The egg incubator: how long an egg takes and when it is ready.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Incubator.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FIncubatorSpec, "ChillFarmGame.Farming.Incubator", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FIncubatorSpec)

void FIncubatorSpec::Define()
{
	Describe("DaysToHatch", [this]()
	{
		It("is 3 for chicken, 4 for duck, 5 for goose", [this]()
		{
			TestEq(*this, TEXT("Chicken"), Incubator::DaysToHatch(EIncubatorEgg::Chicken), 3);
			TestEq(*this, TEXT("Duck"), Incubator::DaysToHatch(EIncubatorEgg::Duck), 4);
			TestEq(*this, TEXT("Goose"), Incubator::DaysToHatch(EIncubatorEgg::Goose), 5);
		});
	});

	Describe("DaysLeft", [this]()
	{
		It("counts down and stops at 0 for a chicken placed on day 10", [this]()
		{
			TestEq(*this, TEXT("Day 10"), Incubator::DaysLeft(EIncubatorEgg::Chicken, 10, 10), 3);
			TestEq(*this, TEXT("Day 12"), Incubator::DaysLeft(EIncubatorEgg::Chicken, 10, 12), 1);
			TestEq(*this, TEXT("Day 13"), Incubator::DaysLeft(EIncubatorEgg::Chicken, 10, 13), 0);
			TestEq(*this, TEXT("Day 20"), Incubator::DaysLeft(EIncubatorEgg::Chicken, 10, 20), 0);
			TestEq(*this, TEXT("Day 8 before placement"), Incubator::DaysLeft(EIncubatorEgg::Chicken, 10, 8), 3);
		});

		It("counts down for a duck placed on day 10", [this]()
		{
			TestEq(*this, TEXT("Day 13"), Incubator::DaysLeft(EIncubatorEgg::Duck, 10, 13), 1);
		});

		It("counts down for a goose placed on day 10", [this]()
		{
			TestEq(*this, TEXT("Day 14"), Incubator::DaysLeft(EIncubatorEgg::Goose, 10, 14), 1);
			TestEq(*this, TEXT("Day 15"), Incubator::DaysLeft(EIncubatorEgg::Goose, 10, 15), 0);
		});
	});

	Describe("IsReady", [this]()
	{
		It("is false the day before hatching and true on the hatching day", [this]()
		{
			TestFalse(TEXT("Day 12"), Incubator::IsReady(EIncubatorEgg::Chicken, 10, 12));
			TestTrue(TEXT("Day 13"), Incubator::IsReady(EIncubatorEgg::Chicken, 10, 13));
		});
	});
}

#endif
