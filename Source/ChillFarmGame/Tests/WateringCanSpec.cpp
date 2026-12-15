// How much water a watering can holds and how it is spent and filled.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "WateringCan.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FWateringCanSpec, "ChillFarmGame.Farmer.WateringCan", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWateringCanSpec)

void FWateringCanSpec::Define()
{
	Describe("Capacity", [this]()
	{
		It("is 20, 40 or 70 for tiers 1, 2 and 3, and 0 for anything else", [this]()
		{
			TestEq(*this, TEXT("Tier 1"), WateringCan::Capacity(1), 20);
			TestEq(*this, TEXT("Tier 2"), WateringCan::Capacity(2), 40);
			TestEq(*this, TEXT("Tier 3"), WateringCan::Capacity(3), 70);
			TestEq(*this, TEXT("Tier 0"), WateringCan::Capacity(0), 0);
			TestEq(*this, TEXT("Tier 4"), WateringCan::Capacity(4), 0);
		});
	});

	Describe("Pour", [this]()
	{
		It("waters one tile per unit until the water runs out", [this]()
		{
			int32 Water = 20;
			TestEq(*this, TEXT("Pour 8"), WateringCan::Pour(Water, 8), 8);
			TestEq(*this, TEXT("Water after"), Water, 12);
			TestEq(*this, TEXT("Pour more than there is"), WateringCan::Pour(Water, 24), 12);
			TestEq(*this, TEXT("Water after emptying"), Water, 0);
			TestEq(*this, TEXT("Pour from empty"), WateringCan::Pour(Water, -3), 0);
			TestEq(*this, TEXT("Water still empty"), Water, 0);
		});
	});

	Describe("Refill", [this]()
	{
		It("fills to the tier's capacity without ever removing water", [this]()
		{
			int32 Water = 5;
			TestEq(*this, TEXT("Refill tier 2"), WateringCan::Refill(Water, 2), 35);
			TestEq(*this, TEXT("Water after refill"), Water, 40);
			TestEq(*this, TEXT("Refill a full can"), WateringCan::Refill(Water, 2), 0);
			TestEq(*this, TEXT("Water still full"), Water, 40);

			int32 Partial = 5;
			TestEq(*this, TEXT("Refill an unknown tier"), WateringCan::Refill(Partial, 0), 0);
			TestEq(*this, TEXT("Water unchanged"), Partial, 5);
		});
	});
}

#endif
