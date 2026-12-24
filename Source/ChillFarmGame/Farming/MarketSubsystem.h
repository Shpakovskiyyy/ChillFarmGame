#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "MarketDay.h"

#include "MarketSubsystem.generated.h"


// The market in the first village: the stall to rent and the weekly auction (MarketDay). The shipping bin asks it for
// the stall's bonus; the farmer pays through MarketStation.
UCLASS()
class CHILLFARMGAME_API UMarketSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	const FSavedMarket& GetMarket() const { return Market; }
	void Restore(const FSavedMarket& InMarket) { Market = InMarket; }
	void SetTile(const FIntPoint& InTile) { Market.Tile = InTile; }

	int32 GetToday() const;
	bool IsStallRented() const { return MarketDay::IsRented(Market, GetToday()); }
	void Rent(int32 InDays) { MarketDay::Rent(Market, GetToday(), InDays); }

	// Today's lot. No item on other days, after it is sold, and when the craft book does not have it.
	FAuctionLot GetLot() const;
	// The player's next bid for it. 0 without a lot.
	int32 GetNextBid() const;
	// Bids that. True when it is won.
	bool Bid();

private:
	int32 GetSeed() const;
	static int32 GetWorth(const FAuctionLot& InLot);

private:
	FSavedMarket Market;
};
