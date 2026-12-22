#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FarmInventory.h"

#include "ShippingSubsystem.generated.h"


// All of one crop that was sold in a night. Units of it sell for different prices, so the gold is kept.
struct FSoldCrop
{
	const UCropType* Crop = nullptr;
	int32 Count = 0;
	int32 Gold = 0;
};


// What one night's shipment brought.
struct FShippingPayout
{
	// One entry per crop, however many stacks there were.
	TArray<FSoldCrop> Sold;
	int32 Total = 0;
};


// The shipping bin's contents: produce put in during the day, sold overnight; and the market it is sold to, which
// remembers what it bought recently and pays less for more of the same (MarketPrice).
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

	// What this much more produce of the crop would add to tonight's payout, after what is already in the bin.
	int32 GetShipValue(const UCropType* InCrop, int32 InCount) const;

	const FFarmInventory& GetBin() const { return Bin; }

	// Puts items in the bin. Only produce can be shipped; returns false for anything else.
	bool Ship(EItemKind InKind, const UCropType* InCrop, int32 InCount);

	// What the bin would bring if it were sold now.
	int32 GetBinValue() const;

	// Sells and empties the bin. The market remembers the units.
	FShippingPayout SellAll();

	// The units of each crop the market still remembers buying.
	const FFarmInventory& GetRecentlySold() const { return RecentlySold; }
	// A day passes for the market: it forgets some units of every crop.
	void RecoverMarket();

	// Save game.
	void Restore(const FFarmInventory& InBin, const FFarmInventory& InRecentlySold);

private:
	// What the bin would sell for now, crop by crop.
	FShippingPayout GetPayout() const;

private:
	UPROPERTY()
	FFarmInventory Bin;

	UPROPERTY()
	FFarmInventory RecentlySold;
};
