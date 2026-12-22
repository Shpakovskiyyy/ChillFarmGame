#include "ShippingSubsystem.h"

#include "CropType.h"
#include "ItemRules.h"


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

int32 UShippingSubsystem::GetBinValue() const
{
	int32 Value = 0;
	for (const auto& Stack : Bin.GetStacks()) Value += GetSellPrice(Stack.GetKey()) * Stack.Count;
	return Value;
}

FShippingPayout UShippingSubsystem::SellAll()
{
	FShippingPayout Payout;
	for (const auto& Stack : Bin.GetStacks())
	{
		auto* Sold = Payout.Sold.FindByPredicate([&Stack](const FItemStack& S) { return S.GetKey() == Stack.GetKey(); });
		if (Sold)
		{
			Sold->Count += Stack.Count;
		}
		else
		{
			Payout.Sold.Add(Stack);
		}
	}
	Payout.Total = GetBinValue();
	Bin.Reset();
	return Payout;
}
