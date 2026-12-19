// The next bid at an auction.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "AuctionBid.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FAuctionBidSpec, "ChillFarmGame.Farming.AuctionBid", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAuctionBidSpec)

void FAuctionBidSpec::Define()
{
	Describe("NextBid", [this]()
	{
		It("adds the floor of one twentieth, never less than 10", [this]()
		{
			TestEq(*this, TEXT("0"), AuctionBid::NextBid(0), 10);
			TestEq(*this, TEXT("100"), AuctionBid::NextBid(100), 110);
			TestEq(*this, TEXT("200"), AuctionBid::NextBid(200), 210);
			TestEq(*this, TEXT("1000"), AuctionBid::NextBid(1000), 1050);
			TestEq(*this, TEXT("1019"), AuctionBid::NextBid(1019), 1069);
		});

		It("treats a bid of 0 or less as 0", [this]()
		{
			TestEq(*this, TEXT("-5"), AuctionBid::NextBid(-5), 10);
			TestEq(*this, TEXT("-1000"), AuctionBid::NextBid(-1000), 10);
		});
	});
}

#endif
