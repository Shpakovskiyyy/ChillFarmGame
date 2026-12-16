// How much fertilizer speeds a crop up.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FertilizerBoost.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFertilizerBoostSpec, "ChillFarmGame.Crops.FertilizerBoost", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFertilizerBoostSpec)

void FFertilizerBoostSpec::Define()
{
	Describe("GrowthPercent", [this]()
	{
		It("gives 100, 110, 125 and 150 for grades 0 to 3", [this]()
		{
			TestEq(*this, TEXT("Grade 0"), FertilizerBoost::GrowthPercent(0), 100);
			TestEq(*this, TEXT("Grade 1"), FertilizerBoost::GrowthPercent(1), 110);
			TestEq(*this, TEXT("Grade 2"), FertilizerBoost::GrowthPercent(2), 125);
			TestEq(*this, TEXT("Grade 3"), FertilizerBoost::GrowthPercent(3), 150);
		});

		It("clamps a grade below 0 to grade 0 and above 3 to grade 3", [this]()
		{
			TestEq(*this, TEXT("Grade -1"), FertilizerBoost::GrowthPercent(-1), 100);
			TestEq(*this, TEXT("Grade 4"), FertilizerBoost::GrowthPercent(4), 150);
		});
	});

	Describe("GrowthDays", [this]()
	{
		It("shortens the days by the grade's speed", [this]()
		{
			TestEq(*this, TEXT("(10, 0)"), FertilizerBoost::GrowthDays(10, 0), 10);
			TestEq(*this, TEXT("(10, 1)"), FertilizerBoost::GrowthDays(10, 1), 10);
			TestEq(*this, TEXT("(10, 2)"), FertilizerBoost::GrowthDays(10, 2), 8);
			TestEq(*this, TEXT("(10, 3)"), FertilizerBoost::GrowthDays(10, 3), 7);
		});

		It("rounds up, and is at least 1 day", [this]()
		{
			TestEq(*this, TEXT("(4, 3) rounds up"), FertilizerBoost::GrowthDays(4, 3), 3);
			TestEq(*this, TEXT("(1, 3)"), FertilizerBoost::GrowthDays(1, 3), 1);
			TestEq(*this, TEXT("(0, 3)"), FertilizerBoost::GrowthDays(0, 3), 1);
		});
	});
}

#endif
