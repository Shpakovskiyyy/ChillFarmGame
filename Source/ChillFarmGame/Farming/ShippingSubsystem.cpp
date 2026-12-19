#include "ShippingSubsystem.h"

#include "CropType.h"
#include "MarketPrice.h"
#include "Wallet.h"


int32 UShippingSubsystem::GetSellPrice(EItemKind InKind, const UCropType* InCrop)
{
	return InKind == EItemKind::Produce && InCrop ? FMath::Max(0, InCrop->SellPrice) : 0;
}

bool UShippingSubsystem::Ship(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (InKind != EItemKind::Produce || !InCrop || InCount < 1) return false;
	Bin.Add(InKind, InCrop, InCount);
	return true;
}

int32 UShippingSubsystem::GetShipValue(const UCropType* InCrop, int32 InCount) const
{
	const int32 Before = RecentlySold.Count(EItemKind::Produce, InCrop) + Bin.Count(EItemKind::Produce, InCrop);
	return MarketPrice::GetBatchValue(GetSellPrice(EItemKind::Produce, InCrop), Before, InCount);
}

FShippingPayout UShippingSubsystem::GetPayout() const
{
	FShippingPayout Payout;
	int64 Total = 0;
	for (const auto& Stack : Bin.GetStacks())
	{
		// The whole crop at once: priced stack by stack, each would start at the full price again.
		if (Payout.Sold.ContainsByPredicate([&Stack](const FSoldCrop& InSold) { return InSold.Crop == Stack.Crop; })) continue;

		auto& Sold = Payout.Sold.AddDefaulted_GetRef();
		Sold.Crop = Stack.Crop;
		Sold.Count = Bin.Count(Stack.Kind, Stack.Crop);
		Sold.Gold = MarketPrice::GetBatchValue(GetSellPrice(Stack.Kind, Stack.Crop), RecentlySold.Count(Stack.Kind, Stack.Crop), Sold.Count);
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
	for (const auto& Sold : Payout.Sold) RecentlySold.Add(EItemKind::Produce, Sold.Crop, Sold.Count);
	Bin.Reset();
	return Payout;
}

void UShippingSubsystem::RecoverMarket()
{
	FFarmInventory Remembered;
	for (const auto& Stack : RecentlySold.GetStacks())
	{
		if (Remembered.Has(Stack.Kind, Stack.Crop)) continue;
		Remembered.Add(Stack.Kind, Stack.Crop, MarketPrice::Recover(RecentlySold.Count(Stack.Kind, Stack.Crop), 1));
	}
	RecentlySold = Remembered;
}

void UShippingSubsystem::Restore(const FFarmInventory& InBin, const FFarmInventory& InRecentlySold)
{
	Bin = InBin;
	RecentlySold = InRecentlySold;
}
