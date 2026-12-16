// What a bank account pays on its balance.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Savings.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSavingsSpec, "ChillFarmGame.Farming.Savings", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSavingsSpec)

void FSavingsSpec::Define()
{
	Describe("DailyInterest", [this]()
	{
		It("is 1 percent of the balance, rounded down", [this]()
		{
			TestEq(*this, TEXT("0 earns nothing"), Savings::DailyInterest(0), 0);
			TestEq(*this, TEXT("99 rounds down to 0"), Savings::DailyInterest(99), 0);
			TestEq(*this, TEXT("100 pays 1"), Savings::DailyInterest(100), 1);
			TestEq(*this, TEXT("2599 pays 25"), Savings::DailyInterest(2599), 25);
		});

		It("never pays more than the daily cap", [this]()
		{
			TestEq(*this, TEXT("5000 pays the cap"), Savings::DailyInterest(5000), 50);
			TestEq(*this, TEXT("100000 is capped"), Savings::DailyInterest(100000), 50);
		});

		It("earns nothing on a balance of 0 or less", [this]()
		{
			TestEq(*this, TEXT("0"), Savings::DailyInterest(0), 0);
			TestEq(*this, TEXT("negative"), Savings::DailyInterest(-10), 0);
		});
	});

	Describe("Compound", [this]()
	{
		It("adds the daily interest once per day, recomputing each day", [this]()
		{
			// 1000 -> 1010 -> 1020 -> 1030
			TestEq(*this, TEXT("1000 for 3 days"), Savings::Compound(1000, 3), 1030);
			// 5000 earns the cap of 50 each day: 5000 -> 5050 -> 5100
			TestEq(*this, TEXT("5000 for 2 days"), Savings::Compound(5000, 2), 5100);
			// 100 -> 101 -> 102
			TestEq(*this, TEXT("100 for 2 days"), Savings::Compound(100, 2), 102);
		});

		It("changes nothing when there is nothing to grow or no days", [this]()
		{
			TestEq(*this, TEXT("0 balance stays 0"), Savings::Compound(0, 5), 0);
			TestEq(*this, TEXT("0 days changes nothing"), Savings::Compound(1000, 0), 1000);
			TestEq(*this, TEXT("negative days changes nothing"), Savings::Compound(1000, -1), 1000);
		});
	});
}

#endif
