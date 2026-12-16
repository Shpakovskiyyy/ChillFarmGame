// How much money a crop earns per day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ProfitPerDay.h"

using namespace TileTestUtils;

namespace ProfitPerDaySpecPrivate
{
	constexpr float ProfitTolerance = 0.001f;

	bool TestEqProfit(FAutomationTestBase& Test, const TCHAR* What, float Actual, float Expected)
	{
		if (FMath::IsNearlyEqual(Actual, Expected, ProfitTolerance)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), What, Expected, Actual));
		return false;
	}
}

using namespace ProfitPerDaySpecPrivate;

BEGIN_DEFINE_SPEC(FProfitPerDaySpec, "ChillFarmGame.Farming.ProfitPerDay", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FProfitPerDaySpec)

void FProfitPerDaySpec::Define()
{
	Describe("Get", [this]()
	{
		It("splits the profit over the grow days", [this]()
		{
			TestEqProfit(*this, TEXT("Profit over days"), ProfitPerDay::Get(100, 20, 4), 20.f);
			TestEqProfit(*this, TEXT("Break-even"), ProfitPerDay::Get(50, 50, 3), 0.f);
			TestEqProfit(*this, TEXT("Loss"), ProfitPerDay::Get(30, 60, 3), -10.f);
			TestEqProfit(*this, TEXT("Fractional result"), ProfitPerDay::Get(10, 1, 2), 4.5f);
		});

		It("counts grow days below 1 as 1", [this]()
		{
			TestEqProfit(*this, TEXT("0 grow days"), ProfitPerDay::Get(100, 20, 0), 80.f);
			TestEqProfit(*this, TEXT("Negative grow days"), ProfitPerDay::Get(100, 20, -5), 80.f);
		});
	});
}

#endif
