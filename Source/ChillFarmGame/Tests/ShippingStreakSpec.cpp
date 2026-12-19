// How much a shipping streak pays on top of a sale.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShippingStreak.h"

using namespace TileTestUtils;

using namespace ShippingStreak;

BEGIN_DEFINE_SPEC(FShippingStreakSpec, "ChillFarmGame.Farming.ShippingStreak", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShippingStreakSpec)

void FShippingStreakSpec::Define()
{
	Describe("BonusPercent", [this]()
	{
		It("pays nothing for a streak of 0 or 1 days", [this]()
		{
			TestEq(*this, TEXT("0 days"), BonusPercent(0), 0);
			TestEq(*this, TEXT("1 day"), BonusPercent(1), 0);
		});

		It("pays 2 percent per day in a row after the first", [this]()
		{
			TestEq(*this, TEXT("2 days"), BonusPercent(2), 2);
			TestEq(*this, TEXT("6 days"), BonusPercent(6), 10);
		});

		It("never pays more than the cap", [this]()
		{
			TestEq(*this, TEXT("11 days reaches the cap"), BonusPercent(11), ShippingStreak::MaxBonusPercent);
			TestEq(*this, TEXT("30 days stays at the cap"), BonusPercent(30), ShippingStreak::MaxBonusPercent);
		});

		It("counts a negative streak as 0", [this]()
		{
			TestEq(*this, TEXT("-5 days"), BonusPercent(-5), 0);
		});
	});

	Describe("Apply", [this]()
	{
		It("adds the streak bonus in whole numbers", [this]()
		{
			TestEq(*this, TEXT("500 at 6 days"), Apply(500, 6), 550);
			TestEq(*this, TEXT("99 at 2 days"), Apply(99, 2), 100);
		});

		It("counts a negative value as 0", [this]()
		{
			TestEq(*this, TEXT("-5 at 9 days"), Apply(-5, 9), 0);
			TestEq(*this, TEXT("-5 at 0 days"), Apply(-5, 0), 0);
		});
	});
}

#endif
