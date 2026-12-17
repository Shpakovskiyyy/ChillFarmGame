// What the market stall charges for a stay.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "StallRent.h"

using namespace TileTestUtils;

using namespace StallRent;

BEGIN_DEFINE_SPEC(FStallRentSpec, "ChillFarmGame.Farming.StallRent", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStallRentSpec)

void FStallRentSpec::Define()
{
	Describe("Rent", [this]()
	{
		It("costs nothing for 0 or fewer days", [this]()
		{
			TestEq(*this, TEXT("Zero days"), Rent(0), 0);
			TestEq(*this, TEXT("Negative days"), Rent(-2), 0);
		});

		It("charges 50 for each single day of an unfinished week", [this]()
		{
			TestEq(*this, TEXT("One day"), Rent(1), 50);
		});

		It("charges one week price for any stay of exactly to just under a week", [this]()
		{
			TestEq(*this, TEXT("Six days"), Rent(6), 300);
			TestEq(*this, TEXT("Seven days"), Rent(7), 300);
		});

		It("adds the single-day price on top of each extra week", [this]()
		{
			TestEq(*this, TEXT("Eight days"), Rent(8), 350);
		});

		It("charges two week prices for two weeks", [this]()
		{
			TestEq(*this, TEXT("Fourteen days"), Rent(14), 600);
		});
	});
}

#endif
