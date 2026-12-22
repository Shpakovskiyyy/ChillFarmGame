#pragma once

#include "CoreMinimal.h"

#include "ShopHours.h"
#include "ShopStock.h"
#include "Wallet.h"

#include "ShopCounter.generated.h"

// The outcome of a purchase attempt, checked in this order: Closed, NotInStock, NotEnoughGold.
// Only Bought changes anything. At global scope: the header tool cannot reflect a type declared
// inside a namespace.
UENUM()
enum class EShopBuyResult : uint8
{
	Bought,
	Closed,
	NotInStock,
	NotEnoughGold,
};

// The outcome of a sale attempt: Closed first, like a purchase; then NotSold for an item the shop
// never lists in its list.
UENUM()
enum class EShopSellResult : uint8
{
	Sold,
	Closed,
	NotSold,
};

// What a save carries about the shop: the gold spent per day number. Plain struct, like FShopHours
// and FarmlandRevert::FNeglectedTile; the item list and the hours are owner configuration, and
// stock and prices are functions of the day, so none of them is saved.
struct FShopCounterSave
{
	TMap<int32, int32> SpentByDay;   // day number -> gold spent at the shop that day
};

// One shop counter: the list of items it deals in, when it is open, and what the farmer spent
// here per day. It joins the existing pure rules (ShopHours, ShopStock, ShopPrice, FWallet); it
// copies none of their numbers. Plain state, not a UObject: nothing is wired to it yet.
struct CHILLFARMGAME_API FShopCounter
{
	TArray<FShopItem> Items;   // the full list the shop deals in; data, set by the owner
	FShopHours Hours;          // defaults as in FShopHours (open 9..17, closed weekday 6)

	// Closed when the hours say shut; else NotInStock when the item is not in ShopStock::GetStock
	// for the day; else NotEnoughGold when the wallet cannot pay. Only Bought spends the gold and
	// records the day's spend. The price is ShopPrice::Get(entry price, Day, Hearts).
	EShopBuyResult Buy(const FName& InItem, int32 InDay, float InClockHour, int32 InHearts, FWallet& InOutWallet);

	// Closed when the hours say shut; else NotSold when no entry of Items has the name; else Sold:
	// the wallet earns half the base price, rounded down. Season and FromYear are not checked, so an
	// out-of-season item can still be sold.
	EShopSellResult Sell(const FName& InItem, int32 InDay, float InClockHour, FWallet& InOutWallet);

	// The gold spent at the shop on that day; 0 for a day with no entry.
	int32 SpentOn(int32 InDay) const;

	// The save state: the gold spent per day. SetSave replaces it (loading a save).
	const FShopCounterSave& GetSave() const { return Save; }
	void SetSave(const FShopCounterSave& InSave) { Save = InSave; }

private:
	FShopCounterSave Save;
};
