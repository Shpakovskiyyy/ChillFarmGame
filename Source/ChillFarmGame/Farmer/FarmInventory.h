#pragma once

#include "CoreMinimal.h"

#include "HarvestQuality.h"

#include "FarmInventory.generated.h"

class UCropType;
class UItemType;


// What an item is. Seeds, produce and preserves come from a crop; goods are everything else (UItemType).
// Saved by name.
UENUM(BlueprintType)
enum class EItemKind : uint8
{
	Seed,
	Produce,
	Goods,
	Preserves,
};


// One item, without a count: the kind and the crop it comes from or, for goods, the item type.
struct FItemKey
{
	EItemKind Kind = EItemKind::Seed;
	const UCropType* Crop = nullptr;
	const UItemType* Item = nullptr;
	// Only produce differs in it; everything else is Normal.
	EHarvestQuality Quality = EHarvestQuality::Normal;

	static FItemKey OfCrop(EItemKind InKind, const UCropType* InCrop, EHarvestQuality InQuality = EHarvestQuality::Normal) { return { InKind, InCrop, nullptr, InQuality }; }
	static FItemKey OfGoods(const UItemType* InItem) { return { EItemKind::Goods, nullptr, InItem }; }

	// Exactly the one thing its kind needs is set.
	bool IsValid() const { return Kind == EItemKind::Goods ? Item && !Crop : Crop && !Item; }

	FItemKey WithQuality(EHarvestQuality InQuality) const { return { Kind, Crop, Item, InQuality }; }

	bool operator==(const FItemKey& Other) const { return Kind == Other.Kind && Crop == Other.Crop && Item == Other.Item && Quality == Other.Quality; }
	bool operator!=(const FItemKey& Other) const { return !(*this == Other); }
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

	// Set for goods, instead of the crop.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<const UItemType> Item = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	EHarvestQuality Quality = EHarvestQuality::Normal;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	int32 Count = 0;

	FItemKey GetKey() const { return { Kind, Crop.Get(), Item.Get(), Quality }; }
	bool IsItem(EItemKind InKind, const UCropType* InCrop) const { return Kind == InKind && Crop == InCrop; }
};


// What the player carries, counted per item.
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
	int32 Count(const FItemKey& InItem) const;
	// Of every quality.
	int32 Count(EItemKind InKind, const UCropType* InCrop) const;
	bool Has(const FItemKey& InItem, int32 InCount = 1) const { return Count(InItem) >= InCount; }
	bool Has(EItemKind InKind, const UCropType* InCrop, int32 InCount = 1) const { return Count(InKind, InCrop) >= InCount; }

	// Fills the item's stacks, then starts new ones at the end. Returns the new count. Nothing is added for a
	// missing crop or item type, or a count below 1.
	int32 Add(const FItemKey& InItem, int32 InCount);
	int32 Add(EItemKind InKind, const UCropType* InCrop, int32 InCount) { return Add(FItemKey::OfCrop(InKind, InCrop), InCount); }

	// Takes the items, from the last stack first, or nothing when there are not enough. An emptied stack
	// goes away.
	bool Remove(const FItemKey& InItem, int32 InCount);
	// Of any quality, the worst first.
	bool Remove(EItemKind InKind, const UCropType* InCrop, int32 InCount);

	// The crops whose seeds are carried, each once, in stack order.
	TArray<const UCropType*> GetSeedCrops() const { return GetCrops(EItemKind::Seed); }
	// The same for any kind that comes from a crop.
	TArray<const UCropType*> GetCrops(EItemKind InKind) const;
	// The item types of the goods carried, each once, in stack order.
	TArray<const UItemType*> GetGoods() const;

	const TArray<FItemStack>& GetStacks() const { return Stacks; }
	bool IsEmpty() const { return Stacks.IsEmpty(); }
	void Reset() { Stacks.Reset(); }

private:
	UPROPERTY(VisibleAnywhere, Category = "Inventory")
	TArray<FItemStack> Stacks;
};
