// How much feed the animals eat from the feed store.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FeedStore.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FAnimalFeedStoreSpec, "ChillFarmGame.Farming.FeedStore", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAnimalFeedStoreSpec)

void FAnimalFeedStoreSpec::Define()
{
	Describe("Feed", [this]()
	{
		It("gives one unit per animal while the store lasts", [this]()
		{
			auto Store = 10;
			TestEq(*this, TEXT("Fed 3 of 10"), FeedStore::Feed(Store, 3), 3);
			TestEq(*this, TEXT("Left 7"), Store, 7);
		});

		It("feeds only what the store has when it runs out", [this]()
		{
			auto Store = 2;
			TestEq(*this, TEXT("Fed 2 of 2"), FeedStore::Feed(Store, 5), 2);
			TestEq(*this, TEXT("Left 0"), Store, 0);
		});

		It("leaves the store alone for a negative animal count", [this]()
		{
			auto Store = 5;
			TestEq(*this, TEXT("Fed 0"), FeedStore::Feed(Store, -1), 0);
			TestEq(*this, TEXT("Store unchanged"), Store, 5);
		});
	});

	Describe("GetDaysLeft", [this]()
	{
		It("rounds the days down to whole ones", [this]()
		{
			TestEq(*this, TEXT("10 feed, 3 animals"), FeedStore::GetDaysLeft(10, 3), 3);
		});

		It("is 0 when the store cannot cover a day", [this]()
		{
			TestEq(*this, TEXT("2 feed, 5 animals"), FeedStore::GetDaysLeft(2, 5), 0);
		});

		It("is 0 when there are no animals", [this]()
		{
			TestEq(*this, TEXT("10 feed, 0 animals"), FeedStore::GetDaysLeft(10, 0), 0);
		});

		It("counts negative numbers as 0", [this]()
		{
			TestEq(*this, TEXT("-5 feed, 3 animals"), FeedStore::GetDaysLeft(-5, 3), 0);
			TestEq(*this, TEXT("10 feed, -1 animals"), FeedStore::GetDaysLeft(10, -1), 0);
		});
	});
}

#endif
