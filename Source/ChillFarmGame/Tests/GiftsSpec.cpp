// What a villager gains from a gift, by taste and birthday.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Gifts.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FGiftsSpec, "ChillFarmGame.Farming.Gifts", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FGiftsSpec)

void FGiftsSpec::Define()
{
	Describe("GetPoints", [this]()
	{
		It("gives every taste its own points on an ordinary day", [this]()
		{
			TestEq(*this, TEXT("Loved"), Gifts::GetPoints(EGiftTaste::Loved, false), 8);
			TestEq(*this, TEXT("Liked"), Gifts::GetPoints(EGiftTaste::Liked, false), 4);
			TestEq(*this, TEXT("Neutral"), Gifts::GetPoints(EGiftTaste::Neutral, false), 1);
			TestEq(*this, TEXT("Disliked"), Gifts::GetPoints(EGiftTaste::Disliked, false), -4);
		});

		It("triples every taste on a birthday", [this]()
		{
			TestEq(*this, TEXT("Loved birthday"), Gifts::GetPoints(EGiftTaste::Loved, true), 24);
			TestEq(*this, TEXT("Liked birthday"), Gifts::GetPoints(EGiftTaste::Liked, true), 12);
			TestEq(*this, TEXT("Neutral birthday"), Gifts::GetPoints(EGiftTaste::Neutral, true), 3);
			TestEq(*this, TEXT("Disliked birthday"), Gifts::GetPoints(EGiftTaste::Disliked, true), -12);
		});

		It("keeps Disliked negative, so a birthday makes it worse", [this]()
		{
			TestTrue(TEXT("Birthday disliked is worse"), Gifts::GetPoints(EGiftTaste::Disliked, true) < Gifts::GetPoints(EGiftTaste::Disliked, false));
		});
	});
}

#endif
