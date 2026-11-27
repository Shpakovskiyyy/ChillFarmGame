#include "ShippingSubsystem.h"

#include "CropType.h"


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

int32 UShippingSubsystem::GetBinValue() const
{
	int32 Value = 0;
	for (const FItemStack& Stack : Bin.GetStacks()) Value += GetSellPrice(Stack.Kind, Stack.Crop) * Stack.Count;
	return Value;
}

FShippingPayout UShippingSubsystem::SellAll()
{
	FShippingPayout Payout;
	Payout.Sold = Bin.GetStacks();
	Payout.Total = GetBinValue();
	Bin.Reset();
	return Payout;
}
