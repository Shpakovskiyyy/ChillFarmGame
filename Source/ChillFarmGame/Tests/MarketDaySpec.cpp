#include "MarketDay.h"

#include "CraftBook.h"
#include "TileTestUtils.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMarketDaySpec, "ChillFarmGame.Farming.MarketDay", SpecFlags)
END_DEFINE_SPEC(FMarketDaySpec)

void FMarketDaySpec::Define()
{
	Describe("The stall", [this]()
	{
		It("is rented from today, and longer when paid again", [this]()
		{
			FSavedMarket Market;
			TestFalse(TEXT("Free at first"), MarketDay::IsRented(Market, 1));
			MarketDay::Rent(Market, 10, 1);
			TestTrue(TEXT("Today"), MarketDay::IsRented(Market, 10));
			TestFalse(TEXT("Tomorrow"), MarketDay::IsRented(Market, 11));
			MarketDay::Rent(Market, 10, 7);
			TestEq(*this, TEXT("A week more"), Market.RentedUntil, 17);
		});
	});

	Describe("The auction", [this]()
	{
		It("is on every seventh day", [this]()
		{
			TestFalse(TEXT("Day 6"), MarketDay::IsAuctionDay(6));
			TestTrue(TEXT("Day 7"), MarketDay::IsAuctionDay(7));
			TestEq(*this, TEXT("From day 5"), MarketDay::GetDaysToAuction(5), 2);
			TestEq(*this, TEXT("On the day"), MarketDay::GetDaysToAuction(14), 0);
		});

		It("goes up until the other bidder stops", [this]()
		{
			// Worth 100, so it opens at 75: 85, answered with 95; 105, answered with the limit; 120 wins.
			FSavedMarket Market;
			TestEq(*this, TEXT("Opens at"), MarketDay::GetNextBid(Market, 7, 100), 85);
			TestFalse(TEXT("85 is outbid"), MarketDay::Bid(Market, 7, 100, 110));
			TestEq(*this, TEXT("By"), Market.CurrentBid, 95);
			TestFalse(TEXT("105 is outbid"), MarketDay::Bid(Market, 7, 100, 110));
			TestEq(*this, TEXT("By the limit"), Market.CurrentBid, 110);
			TestTrue(TEXT("120 wins"), MarketDay::Bid(Market, 7, 100, 110));
			TestEq(*this, TEXT("For"), Market.CurrentBid, 120);
			TestTrue(TEXT("Sold"), MarketDay::IsSold(Market, 7));
			TestFalse(TEXT("Only once"), MarketDay::Bid(Market, 7, 100, 110));
		});

		It("starts anew the next week", [this]()
		{
			FSavedMarket Market;
			TestTrue(TEXT("Won last week"), MarketDay::Bid(Market, 7, 100, 0));
			TestFalse(TEXT("Not sold yet"), MarketDay::IsSold(Market, 14));
			TestEq(*this, TEXT("Opens at"), MarketDay::GetNextBid(Market, 14, 100), 85);
			TestFalse(TEXT("Outbid"), MarketDay::Bid(Market, 14, 100, 200));
			TestFalse(TEXT("Still not sold"), MarketDay::IsSold(Market, 14));
		});

		It("never sells below what the lot is worth, and has goods from the book", [this]()
		{
			for (int32 Day = 7; Day <= 700; Day += 7)
			{
				const auto Limit = MarketDay::GetRivalLimit(3, Day, 200);
				TestTrue(TEXT("Limit"), Limit >= 200 && Limit <= 300);
				const auto Lot = MarketDay::GetLot(3, Day);
				TestTrue(TEXT("Some of them"), Lot.Count > 0);
				TestNotNull(TEXT("In the book"), UCraftBook::Get().FindItem(Lot.Item));
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
