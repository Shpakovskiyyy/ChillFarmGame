#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "FarmInventory.h"

#include "ShippingSubsystem.generated.h"


// What one night's shipment brought.
struct FShippingPayout
{
	// The items that were sold, one entry per item however many stacks there were.
	TArray<FItemStack> Sold;
	int32 Total = 0;
};


// The shipping bin's contents: produce and goods put in during the day, sold overnight.
//
// One bin per world, wherever its actor stands: the actor is only the way in. The farmer takes the
// payout in the night step (UDayCycleSubsystem::OnNight), before the morning's autosave.
UCLASS()
class CHILLFARMGAME_API UShippingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// What one item of this kind sells for. Seeds are not bought back.
	static int32 GetSellPrice(EItemKind InKind, const UCropType* InCrop);
	static int32 GetSellPrice(const FItemKey& InItem);

	const FFarmInventory& GetBin() const { return Bin; }

	// Puts items in the bin. Returns false for what cannot be shipped (ItemRules::CanShip): seeds, and goods
	// without a price.
	bool Ship(const FItemKey& InItem, int32 InCount);
	bool Ship(EItemKind InKind, const UCropType* InCrop, int32 InCount) { return Ship(FItemKey::OfCrop(InKind, InCrop), InCount); }

	// What the bin would bring if it were sold now.
	int32 GetBinValue() const;

	// Sells and empties the bin.
	FShippingPayout SellAll();

	// Save game.
	void Restore(const FFarmInventory& InBin) { Bin = InBin; }

private:
	UPROPERTY()
	FFarmInventory Bin;
};
