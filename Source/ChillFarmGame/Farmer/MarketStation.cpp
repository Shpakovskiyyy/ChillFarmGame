#include "MarketStation.h"

#include "CraftBook.h"
#include "DateText.h"
#include "FarmerComponent.h"
#include "ItemType.h"
#include "MarketSubsystem.h"
#include "StallRent.h"

#define LOCTEXT_NAMESPACE "MarketStation"


namespace MarketStation
{
	namespace
	{
		FStationOption MakeRent(const UFarmerComponent& InFarmer, int32 InDays, const FText& InLabel)
		{
			FStationOption Option;
			Option.Verb = EStationVerb::RentStall;
			Option.Count = InDays;
			Option.Money = StallRent::Rent(InDays);
			Option.Label = InLabel;
			Option.Detail = FText::Format(LOCTEXT("Price", "{0}g"), FText::AsNumber(Option.Money));
			Option.bEnabled = InFarmer.GetMoney() >= Option.Money;
			Option.Description = Option.bEnabled
				? FText::Format(LOCTEXT("RentDesc", "What you ship sells for {0}% more"), FText::AsNumber(MarketDay::StallBonusPercent))
				: LOCTEXT("NoMoney", "Not enough money");
			return Option;
		}

		FText DescribeLot(const FAuctionLot& InLot)
		{
			return FText::Format(LOCTEXT("Lot", "{0} x{1}"), UCraftBook::Get().FindItem(InLot.Item)->DisplayName, FText::AsNumber(InLot.Count));
		}
	}

	TArray<FStationOption> GetOptions(const FStationContext& InContext)
	{
		if (!InContext.Market || !InContext.Farmer) return {};
		const auto& Farmer = *InContext.Farmer;

		// Looking costs nothing: a tap must not spend money.
		FStationOption Look;
		Look.Verb = EStationVerb::LookAtMarket;
		Look.Label = LOCTEXT("Look", "Look around");
		Look.Description = LOCTEXT("LookDesc", "Hold to rent the stall or to bid");
		TArray<FStationOption> Options = { Look, MakeRent(Farmer, 1, LOCTEXT("RentDay", "Rent for a day")),
			MakeRent(Farmer, MarketDay::DaysPerWeek, LOCTEXT("RentWeek", "Rent for a week")) };

		const auto Lot = InContext.Market->GetLot();
		if (Lot.Count <= 0) return Options;
		auto& Bid = Options.AddDefaulted_GetRef();
		Bid.Verb = EStationVerb::BidAtAuction;
		Bid.Count = Lot.Count;
		Bid.Item = FItemKey::OfGoods(UCraftBook::Get().FindItem(Lot.Item));
		Bid.Money = InContext.Market->GetNextBid();
		Bid.Label = FText::Format(LOCTEXT("Bid", "Bid for {0}"), DescribeLot(Lot));
		Bid.Detail = FText::Format(LOCTEXT("Price", "{0}g"), FText::AsNumber(Bid.Money));
		Bid.bEnabled = Farmer.GetMoney() >= Bid.Money;
		Bid.Description = Bid.bEnabled ? LOCTEXT("BidDesc", "You only pay if nobody goes higher") : LOCTEXT("NoMoney", "Not enough money");
		return Options;
	}

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Market) return;
		const auto& Market = InContext.Market->GetMarket();
		const auto Today = InContext.Market->GetToday();
		InOutDescription.Lines.Add(MarketDay::IsRented(Market, Today)
			? FText::Format(LOCTEXT("Rented", "The stall is yours until {0}"), FText::FromString(DateText::Format(Market.RentedUntil)))
			: LOCTEXT("Free", "The stall is free"));

		if (!MarketDay::IsAuctionDay(Today))
		{
			InOutDescription.Lines.Add(FText::Format(LOCTEXT("NextAuction", "Auction in {0} {0}|plural(one=day,other=days)"), MarketDay::GetDaysToAuction(Today)));
			return;
		}
		const auto Lot = InContext.Market->GetLot();
		InOutDescription.Lines.Add(Lot.Count > 0 ? FText::Format(LOCTEXT("AuctionToday", "Auction today: {0}"), DescribeLot(Lot)) : LOCTEXT("AuctionOver", "Today's auction is over"));
		if (Lot.Count > 0 && Market.AuctionDay == Today && Market.CurrentBid > 0)
		{
			InOutDescription.Lines.Add(FText::Format(LOCTEXT("Current", "Highest bid: {0}g"), FText::AsNumber(Market.CurrentBid)));
		}
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		if (!InContext.Market || !InContext.Farmer) return false;
		auto& Farmer = *InContext.Farmer;
		switch (InOption.Verb)
		{
			case EStationVerb::LookAtMarket: return true;
			case EStationVerb::RentStall:
				if (!Farmer.TrySpend(StallRent::Rent(InOption.Count))) return false;
				InContext.Market->Rent(InOption.Count);
				return true;
			case EStationVerb::BidAtAuction:
			{
				// The wheel may show an older bid: the price now counts.
				const int32 Price = InContext.Market->GetNextBid();
				const auto Lot = InContext.Market->GetLot();
				if (Lot.Count <= 0 || Price != InOption.Money || Farmer.GetMoney() < Price) return false;
				if (!InContext.Market->Bid()) return true;

				Farmer.TrySpend(Price);
				Farmer.AddItem(FItemKey::OfGoods(UCraftBook::Get().FindItem(Lot.Item)), Lot.Count);
				return true;
			}
			default: return false;
		}
	}

	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext)
	{
		if (!InContext.Market) return FText::GetEmpty();
		const auto& Market = InContext.Market->GetMarket();
		const auto Today = InContext.Market->GetToday();
		switch (InOption.Verb)
		{
			case EStationVerb::LookAtMarket:
			{
				FTileDescription Description;
				Describe(InContext, Description);
				return FText::Join(FText::FromString(TEXT(". ")), Description.Lines);
			}
			case EStationVerb::RentStall:
				return FText::Format(LOCTEXT("Rented", "The stall is yours until {0}"), FText::FromString(DateText::Format(Market.RentedUntil)));
			case EStationVerb::BidAtAuction:
				if (MarketDay::IsSold(Market, Today))
				{
					return FText::Format(LOCTEXT("Won", "Yours for {0}g: {1}"), FText::AsNumber(InOption.Money),
						InOption.Item.Item ? InOption.Item.Item->DisplayName : FText::GetEmpty());
				}
				return FText::Format(LOCTEXT("Outbid", "Someone else bids {0}g"), FText::AsNumber(Market.CurrentBid));
			default: return FText::GetEmpty();
		}
	}
}

#undef LOCTEXT_NAMESPACE
