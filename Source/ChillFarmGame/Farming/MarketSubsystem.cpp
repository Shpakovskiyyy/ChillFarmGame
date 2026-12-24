#include "MarketSubsystem.h"

#include "CraftBook.h"
#include "DayCycleSubsystem.h"
#include "ItemType.h"
#include "WeatherSubsystem.h"

#include "Engine/World.h"


int32 UMarketSubsystem::GetToday() const
{
	const auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	return DayCycle ? DayCycle->GetDay() : 1;
}

int32 UMarketSubsystem::GetSeed() const
{
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	return Weather && Weather->HasSeed() ? Weather->GetSeed() : 0;
}

FAuctionLot UMarketSubsystem::GetLot() const
{
	const auto Today = GetToday();
	if (!MarketDay::IsAuctionDay(Today) || MarketDay::IsSold(Market, Today)) return {};
	const auto Lot = MarketDay::GetLot(GetSeed(), Today);
	return UCraftBook::Get().FindItem(Lot.Item) ? Lot : FAuctionLot();
}

int32 UMarketSubsystem::GetWorth(const FAuctionLot& InLot)
{
	const auto* Item = InLot.Count > 0 ? UCraftBook::Get().FindItem(InLot.Item) : nullptr;
	return Item ? Item->SellPrice * InLot.Count : 0;
}

int32 UMarketSubsystem::GetNextBid() const
{
	const auto Lot = GetLot();
	return Lot.Count > 0 ? MarketDay::GetNextBid(Market, GetToday(), GetWorth(Lot)) : 0;
}

bool UMarketSubsystem::Bid()
{
	const auto Lot = GetLot();
	if (Lot.Count <= 0) return false;
	const auto Today = GetToday();
	const auto Worth = GetWorth(Lot);
	return MarketDay::Bid(Market, Today, Worth, MarketDay::GetRivalLimit(GetSeed(), Today, Worth));
}
