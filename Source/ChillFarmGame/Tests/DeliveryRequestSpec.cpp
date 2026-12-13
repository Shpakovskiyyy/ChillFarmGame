// What a villager pays and when a delivery order stops being valid.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DeliveryRequest.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FDeliveryRequestSpec, "ChillFarmGame.Farming.DeliveryRequest", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDeliveryRequestSpec)

void FDeliveryRequestSpec::Define()
{
	Describe("GetReward", [this]()
	{
		It("pays 150 percent of unit price times count, halves up", [this]()
		{
			TestEq(*this, TEXT("40 x 5"), DeliveryRequest::GetReward(40, 5), 300);
			TestEq(*this, TEXT("15 x 1"), DeliveryRequest::GetReward(15, 1), 23);
		});

		It("pays 0 when the price or the count is not above 0", [this]()
		{
			TestEq(*this, TEXT("0 count"), DeliveryRequest::GetReward(40, 0), 0);
			TestEq(*this, TEXT("negative price"), DeliveryRequest::GetReward(-4, 3), 0);
			TestEq(*this, TEXT("0 price"), DeliveryRequest::GetReward(0, 3), 0);
			TestEq(*this, TEXT("negative count"), DeliveryRequest::GetReward(40, -3), 0);
		});
	});

	Describe("IsExpired", [this]()
	{
		It("expires once today reaches start plus duration", [this]()
		{
			TestFalse(TEXT("Day before the deadline"), DeliveryRequest::IsExpired(10, 3, 12));
			TestTrue(TEXT("The deadline day"), DeliveryRequest::IsExpired(10, 3, 13));
			TestTrue(TEXT("No duration expires on the start day"), DeliveryRequest::IsExpired(10, 0, 10));
			TestFalse(TEXT("Before the start"), DeliveryRequest::IsExpired(10, 3, 9));
		});
	});

	Describe("CanDeliver", [this]()
	{
		It("needs a positive count and enough in hand", [this]()
		{
			TestTrue(TEXT("Exactly enough"), DeliveryRequest::CanDeliver(5, 5));
			TestFalse(TEXT("One too few"), DeliveryRequest::CanDeliver(4, 5));
			TestFalse(TEXT("Nothing asked for"), DeliveryRequest::CanDeliver(5, 0));
			TestTrue(TEXT("More than asked"), DeliveryRequest::CanDeliver(7, 5));
		});
	});
}

#endif
