#pragma once

#include "CoreMinimal.h"
#include "FarmInventory.generated.h"

class UCropType;


// What an item is. Every item so far comes from a crop: its seeds and what a harvest gives.
UENUM(BlueprintType)
enum class EItemKind : uint8
{
	Seed,
	Produce,
};


// A pile of one item.
USTRUCT(BlueprintType)
struct FItemStack
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	EItemKind Kind = EItemKind::Seed;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<const UCropType> Crop = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	int32 Count = 0;

	bool IsItem(EItemKind InKind, const UCropType* InCrop) const { return Kind == InKind && Crop == InCrop; }
};


// What the player carries: seeds and produce, counted per crop.
//
// Plain data with its rules, no world: the farmer component owns one, the save copies it, specs build
// their own. Stacks keep the order the items were first picked up, so the tool wheel does not shuffle
// its slots when a count changes. A stack holds StorageStacks::MaxStack items; more of the same item
// starts another stack. There is no limit on the number of stacks: the load slows the farmer instead.
USTRUCT(BlueprintType)
struct CHILLFARMGAME_API FFarmInventory
{
	GENERATED_BODY()

public:
	// Over all stacks of the item.
	int32 Count(EItemKind InKind, const UCropType* InCrop) const;
	bool Has(EItemKind InKind, const UCropType* InCrop, int32 InCount = 1) const { return Count(InKind, InCrop) >= InCount; }

	// Fills the item's stacks, then starts new ones at the end. Returns the new count. Nothing is added for a
	// missing crop or a count below 1.
	int32 Add(EItemKind InKind, const UCropType* InCrop, int32 InCount);

	// Takes the items, from the last stack first, or nothing when there are not enough. An emptied stack
	// goes away.
	bool Remove(EItemKind InKind, const UCropType* InCrop, int32 InCount);

	// The crops whose seeds are carried, each once, in stack order.
	TArray<const UCropType*> GetSeedCrops() const;

	const TArray<FItemStack>& GetStacks() const { return Stacks; }
	bool IsEmpty() const { return Stacks.IsEmpty(); }
	void Reset() { Stacks.Reset(); }

private:
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	TArray<FItemStack> Stacks;
};
