#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FarmInventory.h"

#include "ShippingSubsystem.generated.h"


// All of one item that was sold in a night. Units of it sell for different prices, so the gold is kept.
struct FSoldItem
{
	FItemKey Item;
	int32 Count = 0;
	int32 Gold = 0;
};


// What one night's shipment brought.
struct FShippingPayout
{
	// One entry per item, however many stacks there were.
	TArray<FSoldItem> Sold;
	// What shipping day after day added (ShippingStreak), already in the total.
	int32 StreakBonus = 0;
	// What the rented market stall added (MarketDay), also in the total.
	int32 StallBonus = 0;
	int32 Total = 0;
};


// The shipping bin's contents: produce and goods put in during the day, sold overnight; and the market it is sold to,
// which remembers what it bought recently and pays less for more of the same (MarketPrice).
//
// One bin per world, wherever its actor stands: the actor is only the way in. The farmer takes the
// payout in the night step (UDayCycleSubsystem::OnNight), before the morning's autosave.
UCLASS()
class CHILLFARMGAME_API UShippingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// What one item of this kind sells for to a market that has had none lately. Seeds are not bought back.
	static int32 GetSellPrice(EItemKind InKind, const UCropType* InCrop);
	static int32 GetSellPrice(const FItemKey& InItem);

	// What all of these would add to tonight's payout, after what is already in the bin.
	int32 GetShipValue(const FFarmInventory& InItems) const;
	// What this many more of the item would add to tonight's payout, after what is already in the bin.
	int32 GetShipValue(const FItemKey& InItem, int32 InCount) const;
	int32 GetShipValue(const UCropType* InCrop, int32 InCount) const { return GetShipValue(FItemKey::OfCrop(EItemKind::Produce, InCrop), InCount); }

	const FFarmInventory& GetBin() const { return Bin; }

	// Puts items in the bin. Returns false for what cannot be shipped (ItemRules::CanShip): seeds, and goods
	// without a price.
	bool Ship(const FItemKey& InItem, int32 InCount);
	bool Ship(EItemKind InKind, const UCropType* InCrop, int32 InCount) { return Ship(FItemKey::OfCrop(InKind, InCrop), InCount); }

	// What the bin would bring if it were sold now.
	int32 GetBinValue() const;

	// Sells and empties the bin. The market remembers the units.
	FShippingPayout SellAll();

	// The units of each item the market still remembers buying. It does not tell qualities apart: all are Normal.
	const FFarmInventory& GetRecentlySold() const { return RecentlySold; }
	// A day passes for the market: it forgets some units of every item.
	void RecoverMarket();

	// Nights in a row that sold something.
	int32 GetStreak() const { return Streak; }

	// Save game.
	void Restore(const FFarmInventory& InBin, const FFarmInventory& InRecentlySold, int32 InStreak = 0);

private:
	// What these would sell for now, item by item. The market takes the best quality of a crop first, and every
	// quality of it counts towards the same price drop.
	FShippingPayout GetPayout(const FFarmInventory& InItems) const;

private:
	UPROPERTY()
	FFarmInventory Bin;

	UPROPERTY()
	FFarmInventory RecentlySold;

	int32 Streak = 0;
};
