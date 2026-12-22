#include "ShippingSubsystem.h"

#include "CropType.h"
#include "ItemRules.h"
#include "MarketPrice.h"
#include "Wallet.h"


int32 UShippingSubsystem::GetSellPrice(EItemKind InKind, const UCropType* InCrop)
{
	return GetSellPrice(FItemKey::OfCrop(InKind, InCrop));
}

int32 UShippingSubsystem::GetSellPrice(const FItemKey& InItem)
{
	return ItemRules::GetSellPrice(InItem);
}

bool UShippingSubsystem::Ship(const FItemKey& InItem, int32 InCount)
{
	if (!ItemRules::CanShip(InItem) || InCount < 1) return false;
	Bin.Add(InItem, InCount);
	return true;
}

int32 UShippingSubsystem::GetShipValue(const FItemKey& InItem, int32 InCount) const
{
	const int32 Before = RecentlySold.Count(InItem) + Bin.Count(InItem);
	return MarketPrice::GetBatchValue(GetSellPrice(InItem), Before, InCount);
}

FShippingPayout UShippingSubsystem::GetPayout() const
{
	FShippingPayout Payout;
	int64 Total = 0;
	for (const auto& Stack : Bin.GetStacks())
	{
		// The whole item at once: priced stack by stack, each would start at the full price again.
		const auto Item = Stack.GetKey();
		if (Payout.Sold.ContainsByPredicate([&Item](const FSoldItem& InSold) { return InSold.Item == Item; })) continue;

		auto& Sold = Payout.Sold.AddDefaulted_GetRef();
		Sold.Item = Item;
		Sold.Count = Bin.Count(Item);
		Sold.Gold = MarketPrice::GetBatchValue(GetSellPrice(Item), RecentlySold.Count(Item), Sold.Count);
		Total += Sold.Gold;
	}
	Payout.Total = static_cast<int32>(FMath::Min<int64>(Total, FWallet::GoldCap));
	return Payout;
}

int32 UShippingSubsystem::GetBinValue() const
{
	return GetPayout().Total;
}

FShippingPayout UShippingSubsystem::SellAll()
{
	const auto Payout = GetPayout();
	for (const auto& Sold : Payout.Sold) RecentlySold.Add(Sold.Item, Sold.Count);
	Bin.Reset();
	return Payout;
}

void UShippingSubsystem::RecoverMarket()
{
	FFarmInventory Remembered;
	for (const auto& Stack : RecentlySold.GetStacks())
	{
		const auto Item = Stack.GetKey();
		if (Remembered.Has(Item)) continue;
		Remembered.Add(Item, MarketPrice::Recover(RecentlySold.Count(Item), 1));
	}
	RecentlySold = Remembered;
}

void UShippingSubsystem::Restore(const FFarmInventory& InBin, const FFarmInventory& InRecentlySold)
{
	Bin = InBin;
	RecentlySold = InRecentlySold;
}
