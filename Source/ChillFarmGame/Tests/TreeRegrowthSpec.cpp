// Trees grow back after chopping: growing days skip winter, and the stage follows the count.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TreeRegrowth.h"

using namespace TileTestUtils;

// TileTestUtils::ToTestString only prints reflected enums, so stages are compared as int32.
BEGIN_DEFINE_SPEC(FTreeRegrowthSpec, "ChillFarmGame.Resources.TreeRegrowth", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTreeRegrowthSpec)

void FTreeRegrowthSpec::Define()
{
	Describe("CountGrowingDays", [this]()
	{
		It("counts the days after the felling, the felling day itself excluded", [this]()
		{
			TestEq(*this, TEXT("Days 2..4"), TreeRegrowth::CountGrowingDays(1, 4), 3);
			TestEq(*this, TEXT("Same day"), TreeRegrowth::CountGrowingDays(5, 5), 0);
			TestEq(*this, TEXT("Today before the felling"), TreeRegrowth::CountGrowingDays(10, 5), 0);
		});

		It("skips the winter days", [this]()
		{
			// Winter of year 1 is days 85..112; 91..100 all fall in it.
			TestEq(*this, TEXT("Inside winter"), TreeRegrowth::CountGrowingDays(90, 100), 0);
			// Days 84..115: 84 is autumn, 85..112 winter, 113..115 spring.
			TestEq(*this, TEXT("Winter crossed once"), TreeRegrowth::CountGrowingDays(83, 115), 4);
		});
	});

	Describe("GetStage", [this]()
	{
		It("follows the growing day counts", [this]()
		{
			TestEq(*this, TEXT("0 days"), static_cast<int32>(TreeRegrowth::GetStage(0)), static_cast<int32>(ETreeGrowth::Stump));
			TestEq(*this, TEXT("2 days"), static_cast<int32>(TreeRegrowth::GetStage(2)), static_cast<int32>(ETreeGrowth::Stump));
			TestEq(*this, TEXT("3 days"), static_cast<int32>(TreeRegrowth::GetStage(3)), static_cast<int32>(ETreeGrowth::Sapling));
			TestEq(*this, TEXT("9 days"), static_cast<int32>(TreeRegrowth::GetStage(9)), static_cast<int32>(ETreeGrowth::Sapling));
			TestEq(*this, TEXT("10 days"), static_cast<int32>(TreeRegrowth::GetStage(10)), static_cast<int32>(ETreeGrowth::Young));
			TestEq(*this, TEXT("20 days"), static_cast<int32>(TreeRegrowth::GetStage(20)), static_cast<int32>(ETreeGrowth::Young));
			TestEq(*this, TEXT("21 days"), static_cast<int32>(TreeRegrowth::GetStage(21)), static_cast<int32>(ETreeGrowth::Grown));
		});
	});
}

#endif
