#include "ShopCounter.h"

#include "ShopPrice.h"

namespace
{
	// The price the shop pays for one item back: half the base price, integer division so an odd
	// price rounds down. A formula constant, like the 2.f of a midpoint.
	constexpr int32 SellPriceDivisor = 2;
}

EShopBuyResult FShopCounter::Buy(const FName& InItem, int32 InDay, float InClockHour, int32 InHearts, FWallet& InOutWallet)
{
	if (!ShopHours::IsOpen(InDay, InClockHour, Hours)) return EShopBuyResult::Closed;

	const auto Today = ShopStock::GetStock(Items, InDay);
	const auto* Found = Today.FindByPredicate([InItem](const FShopItem& Entry) { return Entry.Item == InItem; });
	if (!Found) return EShopBuyResult::NotInStock;

	const auto Price = ShopPrice::Get(Found->Price, InDay, InHearts);
	if (!InOutWallet.Spend(Price)) return EShopBuyResult::NotEnoughGold;

	Save.SpentByDay.FindOrAdd(InDay) += Price;
	return EShopBuyResult::Bought;
}

EShopSellResult FShopCounter::Sell(const FName& InItem, int32 InDay, float InClockHour, FWallet& InOutWallet)
{
	if (!ShopHours::IsOpen(InDay, InClockHour, Hours)) return EShopSellResult::Closed;

	const auto* Found = Items.FindByPredicate([InItem](const FShopItem& Entry) { return Entry.Item == InItem; });
	if (!Found) return EShopSellResult::NotSold;

	InOutWallet.Earn(Found->Price / SellPriceDivisor);
	return EShopSellResult::Sold;
}

int32 FShopCounter::SpentOn(int32 InDay) const
{
	const auto* Found = Save.SpentByDay.Find(InDay);
	return Found ? *Found : 0;
}
