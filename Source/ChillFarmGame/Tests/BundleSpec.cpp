// A pure rule: delivery bundle.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Bundle.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBundleSpec, "ChillFarmGame.Farming.Bundle", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBundleSpec)

void FBundleSpec::Define()
{
	Describe("Deposit", [this]()
	{
		It("accepts at most what is still missing of a required item", [this]()
		{
			FBundle Bundle;
			Bundle.Required.Add(1, 3);
			Bundle.Required.Add(2, 2);

			TestEq(*this, TEXT("first deposit"), Bundle.Deposit(1, 2), 2);
			TestEq(*this, TEXT("more than still missing"), Bundle.Deposit(1, 5), 1);
			TestEq(*this, TEXT("item not required"), Bundle.Deposit(3, 4), 0);
			TestEq(*this, TEXT("negative count"), Bundle.Deposit(2, -1), 0);
			TestEq(*this, TEXT("zero count"), Bundle.Deposit(2, 0), 0);
			TestEq(*this, TEXT("unknown item with no requirement"), Bundle.Missing(3), 0);
		});

		It("accepts nothing on a bundle with nothing required", [this]()
		{
			FBundle Bundle;
			TestEq(*this, TEXT("deposit on empty"), Bundle.Deposit(1, 3), 0);
			TestEq(*this, TEXT("missing on empty"), Bundle.Missing(1), 0);
		});
	});

	Describe("Missing", [this]()
	{
		It("drops to 0 as an item is given its required count", [this]()
		{
			FBundle Bundle;
			Bundle.Required.Add(1, 3);
			Bundle.Required.Add(2, 2);

			TestEq(*this, TEXT("nothing given yet"), Bundle.Missing(1), 3);
			Bundle.Deposit(1, 1);
			TestEq(*this, TEXT("one given"), Bundle.Missing(1), 2);
			Bundle.Deposit(1, 2);
			TestEq(*this, TEXT("all given"), Bundle.Missing(1), 0);
		});
	});

	Describe("IsComplete", [this]()
	{
		It("is false while anything is missing and true once every requirement is met", [this]()
		{
			FBundle Bundle;
			Bundle.Required.Add(1, 3);
			Bundle.Required.Add(2, 2);

			TestEq(*this, TEXT("first deposit"), Bundle.Deposit(1, 2), 2);
			TestEq(*this, TEXT("more than still missing"), Bundle.Deposit(1, 5), 1);
			TestEq(*this, TEXT("item not required"), Bundle.Deposit(3, 4), 0);
			TestEq(*this, TEXT("negative count"), Bundle.Deposit(2, -1), 0);

			TestEq(*this, TEXT("missing 1"), Bundle.Missing(1), 0);
			TestEq(*this, TEXT("missing 2"), Bundle.Missing(2), 2);
			TestEq(*this, TEXT("missing 3"), Bundle.Missing(3), 0);
			TestFalse(TEXT("item 2 still missing"), Bundle.IsComplete());

			TestEq(*this, TEXT("finish item 2"), Bundle.Deposit(2, 2), 2);
			TestTrue(TEXT("every requirement met"), Bundle.IsComplete());
		});

		It("is true for an empty bundle and for a zero requirement", [this]()
		{
			FBundle Empty;
			TestTrue(TEXT("empty is complete"), Empty.IsComplete());

			FBundle Zero;
			Zero.Required.Add(1, 0);
			TestTrue(TEXT("zero requirement is complete"), Zero.IsComplete());
			TestEq(*this, TEXT("deposit onto a zero requirement"), Zero.Deposit(1, 5), 0);
		});
	});
}

#endif
