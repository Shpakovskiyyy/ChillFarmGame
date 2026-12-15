// The daily earnings ledger: a pure record of earned amounts per day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Earnings.h"

using namespace TileTestUtils;

namespace EarningsSpecPrivate
{
	// The ledger from the task examples: 50 + 30 on day 1, 100 on days 2 and 3, plus entries
	// that must be ignored or land nowhere useful.
	FEarningsLedger MakeExampleLedger()
	{
		FEarningsLedger Ledger;
		Ledger.Add(1, 50);
		Ledger.Add(1, 30);
		Ledger.Add(2, 100);
		Ledger.Add(3, 100);
		Ledger.Add(4, 0);    // zero amount is ignored
		Ledger.Add(0, 10);   // day below 1 is ignored
		Ledger.Add(2, -5);   // negative amount is ignored
		return Ledger;
	}
}

using namespace EarningsSpecPrivate;

BEGIN_DEFINE_SPEC(FEarningsSpec, "ChillFarmGame.Farming.Earnings", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FEarningsSpec)

void FEarningsSpec::Define()
{
	Describe("Add and TotalFor", [this]()
	{
		It("sums the amounts of a day", [this]()
		{
			const FEarningsLedger Ledger = MakeExampleLedger();
			TestEq(*this, TEXT("Day 1"), Ledger.TotalFor(1), 80);
			TestEq(*this, TEXT("Day 2"), Ledger.TotalFor(2), 100);
			TestEq(*this, TEXT("Day 4"), Ledger.TotalFor(4), 0);
			TestEq(*this, TEXT("Day 0"), Ledger.TotalFor(0), 0);
		});

		It("ignores days below 1 and amounts of 0 or less", [this]()
		{
			FEarningsLedger Ledger;
			Ledger.Add(0, 10);
			Ledger.Add(1, 0);
			Ledger.Add(1, -5);
			TestEq(*this, TEXT("Day 0"), Ledger.TotalFor(0), 0);
			TestEq(*this, TEXT("Day 1"), Ledger.TotalFor(1), 0);
			TestEq(*this, TEXT("Empty"), Ledger.Totals.Num(), 0);
		});
	});

	Describe("TotalBetween", [this]()
	{
		It("includes both ends", [this]()
		{
			const FEarningsLedger Ledger = MakeExampleLedger();
			TestEq(*this, TEXT("Days 1 to 3"), Ledger.TotalBetween(1, 3), 280);
			TestEq(*this, TEXT("Days 2 to 3"), Ledger.TotalBetween(2, 3), 200);
			TestEq(*this, TEXT("One day"), Ledger.TotalBetween(2, 2), 100);
		});

		It("gives 0 when the first day is after the last", [this]()
		{
			const FEarningsLedger Ledger = MakeExampleLedger();
			TestEq(*this, TEXT("3 to 1"), Ledger.TotalBetween(3, 1), 0);
		});
	});

	Describe("BestDay", [this]()
	{
		It("is the day with the highest total", [this]()
		{
			const FEarningsLedger Ledger = MakeExampleLedger();
			TestEq(*this, TEXT("Best day"), Ledger.BestDay(), 2);
		});

		It("is the earliest day on a tie", [this]()
		{
			FEarningsLedger Ledger;
			Ledger.Add(5, 100);
			Ledger.Add(2, 100);
			Ledger.Add(9, 100);
			TestEq(*this, TEXT("Earliest of a tie"), Ledger.BestDay(), 2);
		});

		It("is 0 when empty", [this]()
		{
			FEarningsLedger Ledger;
			TestEq(*this, TEXT("Empty"), Ledger.BestDay(), 0);
		});
	});
}

#endif
