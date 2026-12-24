#pragma once

#include "CoreMinimal.h"

#include "MarketDay.generated.h"


// The market as saved: how long the stall is rented and how today's auction stands.
USTRUCT()
struct FSavedMarket
{
	GENERATED_BODY()

	// The last day the stall is rented. 0: never.
	UPROPERTY()
	int32 RentedUntil = 0;

	// The auction the two below belong to. An older day means nobody has bid yet today.
	UPROPERTY()
	int32 AuctionDay = 0;

	// The highest bid of somebody else. 0: none yet.
	UPROPERTY()
	int32 CurrentBid = 0;

	UPROPERTY()
	bool bSold = false;

	// Where the stall stands, so it does not move when a tree falls. None: not chosen yet.
	UPROPERTY()
	FIntPoint Tile = FIntPoint::NoneValue;
};


// One lot of goods.
struct FAuctionLot
{
	// UCraftBook item.
	FName Item;
	int32 Count = 0;
};


// The market's rules: what the rented stall is worth, and the auction held on the last day of every week, with one lot
// and one other bidder whose limit follows from the seed.
namespace MarketDay
{
	inline constexpr int32 DaysPerWeek = 7;

	// What everything in the shipping bin sells for on top while the stall is rented. A week's rent is earned back by
	// selling for 2000 gold in it.
	inline constexpr int32 StallBonusPercent = 15;

	// The other bidder never stops below what the lot sells for, so nothing is won here to sell it again.
	inline constexpr int32 MinLimitPercent = 100;
	inline constexpr int32 MaxLimitPercent = 150;

	// Bidding starts at this much of the lot's worth, so it takes a few bids and not twenty.
	inline constexpr int32 OpeningPercent = 75;

	inline bool IsAuctionDay(int32 InDay) { return InDay > 0 && InDay % DaysPerWeek == 0; }
	inline int32 GetDaysToAuction(int32 InDay) { return (DaysPerWeek - InDay % DaysPerWeek) % DaysPerWeek; }

	CHILLFARMGAME_API FAuctionLot GetLot(int32 InSeed, int32 InDay);

	// The most the other bidder pays for a lot that sells for InWorth.
	CHILLFARMGAME_API int32 GetRivalLimit(int32 InSeed, int32 InDay, int32 InWorth);

	inline bool IsRented(const FSavedMarket& InMarket, int32 InDay) { return InDay <= InMarket.RentedUntil; }

	// Adds days after the ones already paid.
	CHILLFARMGAME_API void Rent(FSavedMarket& InOutMarket, int32 InDay, int32 InDays);

	// Whether today's lot is already sold.
	CHILLFARMGAME_API bool IsSold(const FSavedMarket& InMarket, int32 InDay);

	// What the player's next bid is for a lot that sells for InWorth.
	CHILLFARMGAME_API int32 GetNextBid(const FSavedMarket& InMarket, int32 InDay, int32 InWorth);

	// Bids that. True when nobody goes higher: the lot is theirs for the bid.
	CHILLFARMGAME_API bool Bid(FSavedMarket& InOutMarket, int32 InDay, int32 InWorth, int32 InRivalLimit);
}
