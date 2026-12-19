// What an order costs to deliver.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DeliveryFee.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FDeliveryFeeSpec, "ChillFarmGame.Farming.DeliveryFee", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDeliveryFeeSpec)

void FDeliveryFeeSpec::Define()
{
	Describe("Fee", [this]()
	{
		It("costs the base fee at distance 0 or less", [this]()
		{
			TestEq(*this, TEXT("(0, 50)"), DeliveryFee::Fee(0, 50), 10);
			TestEq(*this, TEXT("(-5, 0)"), DeliveryFee::Fee(-5, 0), 10);
			TestEq(*this, TEXT("(0, 0)"), DeliveryFee::Fee(0, 0), 10);
		});

		It("adds 2 for every started 100 tiles of distance", [this]()
		{
			TestEq(*this, TEXT("(1, 50)"), DeliveryFee::Fee(1, 50), 12);
			TestEq(*this, TEXT("(100, 50)"), DeliveryFee::Fee(100, 50), 12);
			TestEq(*this, TEXT("(101, 50)"), DeliveryFee::Fee(101, 50), 14);
			TestEq(*this, TEXT("(99, 50)"), DeliveryFee::Fee(99, 50), 12);
			TestEq(*this, TEXT("(200, 50)"), DeliveryFee::Fee(200, 50), 14);
			TestEq(*this, TEXT("(201, 50)"), DeliveryFee::Fee(201, 50), 16);
		});

		It("ships free at an order worth 1000 or more", [this]()
		{
			TestEq(*this, TEXT("(500, 1000)"), DeliveryFee::Fee(500, 1000), 0);
			TestEq(*this, TEXT("(500, 999)"), DeliveryFee::Fee(500, 999), 20);
			TestEq(*this, TEXT("(0, 1000)"), DeliveryFee::Fee(0, 1000), 0);
		});

		It("counts a negative order value as 0", [this]()
		{
			TestEq(*this, TEXT("(-5, -100)"), DeliveryFee::Fee(-5, -100), 10);
			TestEq(*this, TEXT("(150, -1)"), DeliveryFee::Fee(150, -1), 14);
		});
	});
}

#endif
