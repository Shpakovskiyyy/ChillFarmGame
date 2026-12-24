#include "ShippingSubsystem.h"

#include "CropType.h"
#include "ItemRules.h"
#include "MarketPrice.h"
#include "MarketSubsystem.h"
#include "ShippingStreak.h"
#include "Wallet.h"

#include "Engine/World.h"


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
	FFarmInventory Items;
	Items.Add(InItem, InCount);
	return GetShipValue(Items);
}

int32 UShippingSubsystem::GetShipValue(const FFarmInventory& InItems) const
{
	auto Together = Bin;
	for (const auto& Stack : InItems.GetStacks()) Together.Add(Stack.GetKey(), Stack.Count);
	return GetPayout(Together).Total - GetPayout(Bin).Total;
}

FShippingPayout UShippingSubsystem::GetPayout(const FFarmInventory& InItems) const
{
	FShippingPayout Payout;
	int64 Total = 0;
	for (const auto& Stack : InItems.GetStacks())
	{
		// The whole item at once: priced stack by stack, each would start at the full price again.
		const auto Item = Stack.GetKey();
		if (Payout.Sold.ContainsByPredicate([&Item](const FSoldItem& InSold) { return InSold.Item == Item; })) continue;

		auto& Sold = Payout.Sold.AddDefaulted_GetRef();
		Sold.Item = Item;
		Sold.Count = InItems.Count(Item);

		int32 Before = RecentlySold.Count(Item.WithQuality(EHarvestQuality::Normal));
		for (const auto Better : { EHarvestQuality::Normal, EHarvestQuality::Good }) if (Better > Item.Quality) Before += InItems.Count(Item.WithQuality(Better));
		Sold.Gold = MarketPrice::GetBatchValue(GetSellPrice(Item), Before, Sold.Count);
		Total += Sold.Gold;
	}
	const auto Value = static_cast<int32>(FMath::Min<int64>(Total, FWallet::GoldCap));
	Payout.Total = Value;
	if (Payout.Sold.IsEmpty()) return Payout;

	// Tonight is one more day in a row.
	const int64 Bonus = static_cast<int64>(Value) * ShippingStreak::BonusPercent(Streak + 1) / 100;
	Payout.Total = static_cast<int32>(FMath::Min<int64>(Value + Bonus, FWallet::GoldCap));
	Payout.StreakBonus = Payout.Total - Value;

	const auto* Market = GetWorld() ? GetWorld()->GetSubsystem<UMarketSubsystem>() : nullptr;
	if (!Market || !Market->IsStallRented()) return Payout;
	const auto Before = Payout.Total;
	const int64 Stall = static_cast<int64>(Value) * MarketDay::StallBonusPercent / 100;
	Payout.Total = static_cast<int32>(FMath::Min<int64>(Before + Stall, FWallet::GoldCap));
	Payout.StallBonus = Payout.Total - Before;
	return Payout;
}

int32 UShippingSubsystem::GetBinValue() const
{
	return GetPayout(Bin).Total;
}

FShippingPayout UShippingSubsystem::SellAll()
{
	const auto Payout = GetPayout(Bin);
	for (const auto& Sold : Payout.Sold) RecentlySold.Add(Sold.Item.WithQuality(EHarvestQuality::Normal), Sold.Count);
	Streak = Payout.Sold.IsEmpty() ? 0 : Streak + 1;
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

void UShippingSubsystem::Restore(const FFarmInventory& InBin, const FFarmInventory& InRecentlySold, int32 InStreak)
{
	Streak = FMath::Max(0, InStreak);
	Bin = InBin;
	RecentlySold = InRecentlySold;
}
