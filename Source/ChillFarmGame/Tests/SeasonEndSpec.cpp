// Days left in the season.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SeasonEnd.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSeasonEndSpec, "ChillFarmGame.Farming.SeasonEnd", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSeasonEndSpec)

void FSeasonEndSpec::Define()
{
	Describe("DaysLeft", [this]()
	{
		It("counts the days after today in the season", [this]()
		{
			TestEq(*this, TEXT("First day of spring"), SeasonEnd::DaysLeft(1), 27);
			TestEq(*this, TEXT("Middle of spring"), SeasonEnd::DaysLeft(18), 10);
			TestEq(*this, TEXT("Last day of spring"), SeasonEnd::DaysLeft(28), 0);
			TestEq(*this, TEXT("First day of summer"), SeasonEnd::DaysLeft(29), 27);
			TestEq(*this, TEXT("First day of winter"), SeasonEnd::DaysLeft(85), 27);
			TestEq(*this, TEXT("Last day of the year"), SeasonEnd::DaysLeft(112), 0);
			TestEq(*this, TEXT("First day of spring, year 2"), SeasonEnd::DaysLeft(113), 27);
		});

		It("gives 0 for a day below 1", [this]()
		{
			TestEq(*this, TEXT("Day 0"), SeasonEnd::DaysLeft(0), 0);
			TestEq(*this, TEXT("Day -3"), SeasonEnd::DaysLeft(-3), 0);
		});
	});

	Describe("CanFinish", [this]()
	{
		It("is true when the season has enough days left", [this]()
		{
			TestTrue(TEXT("10 days on day 18"), SeasonEnd::CanFinish(10, 18));
			TestFalse(TEXT("11 days on day 18"), SeasonEnd::CanFinish(11, 18));
			TestFalse(TEXT("5 days on the last day"), SeasonEnd::CanFinish(5, 28));
			TestTrue(TEXT("0 days on the last day"), SeasonEnd::CanFinish(0, 28));
		});

		It("counts a negative growth need as 0", [this]()
		{
			TestTrue(TEXT("Negative on the last day"), SeasonEnd::CanFinish(-5, 28));
			TestTrue(TEXT("Negative on day 1"), SeasonEnd::CanFinish(-5, 1));
		});
	});
}

#endif
