#include "FarmInventory.h"

#include "CropType.h"
#include "ItemType.h"
#include "StorageStacks.h"


namespace FarmInventoryPrivate
{
	constexpr EHarvestQuality WorstFirst[] = { EHarvestQuality::Poor, EHarvestQuality::Normal, EHarvestQuality::Good };
}


int32 FFarmInventory::Count(const FItemKey& InItem) const
{
	int32 Total = 0;
	for (const auto& Stack : Stacks) if (Stack.GetKey() == InItem) Total += Stack.Count;
	return Total;
}

int32 FFarmInventory::Count(EItemKind InKind, const UCropType* InCrop) const
{
	int32 Total = 0;
	for (const auto& Stack : Stacks) if (Stack.IsItem(InKind, InCrop)) Total += Stack.Count;
	return Total;
}

int32 FFarmInventory::Add(const FItemKey& InItem, int32 InCount)
{
	if (!InItem.IsValid() || InCount < 1) return Count(InItem);

	int32 Left = InCount;
	for (auto& Stack : Stacks)
	{
		if (Stack.GetKey() != InItem) continue;
		const auto Added = StorageStacks::Add(Stack.Count, Left);
		Stack.Count = Added.Count;
		Left = Added.Leftover;
	}
	while (Left > 0)
	{
		const auto Added = StorageStacks::Add(0, Left);
		auto& Stack = Stacks.AddDefaulted_GetRef();
		Stack.Kind = InItem.Kind;
		Stack.Crop = InItem.Crop;
		Stack.Item = InItem.Item;
		Stack.Quality = InItem.Quality;
		Stack.Count = Added.Count;
		Left = Added.Leftover;
	}
	return Count(InItem);
}

bool FFarmInventory::Remove(const FItemKey& InItem, int32 InCount)
{
	if (InCount < 1) return true;

	if (Count(InItem) < InCount) return false;

	int32 Left = InCount;
	for (int32 Index = Stacks.Num() - 1; Index >= 0 && Left > 0; --Index)
	{
		if (Stacks[Index].GetKey() != InItem) continue;
		const int32 Taken = FMath::Min(Left, Stacks[Index].Count);
		Stacks[Index].Count -= Taken;
		Left -= Taken;
		if (Stacks[Index].Count == 0) Stacks.RemoveAt(Index);
	}
	return true;
}

bool FFarmInventory::Remove(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (Count(InKind, InCrop) < InCount) return false;

	int32 Left = InCount;
	for (const auto Quality : FarmInventoryPrivate::WorstFirst)
	{
		const auto Item = FItemKey::OfCrop(InKind, InCrop, Quality);
		const int32 Taken = FMath::Min(Left, Count(Item));
		Remove(Item, Taken);
		Left -= Taken;
	}
	return true;
}

TArray<const UCropType*> FFarmInventory::GetCrops(EItemKind InKind) const
{
	TArray<const UCropType*> Crops;
	for (const auto& Stack : Stacks) if (Stack.Kind == InKind && Stack.Crop && Stack.Count > 0) Crops.AddUnique(Stack.Crop);
	return Crops;
}

TArray<const UItemType*> FFarmInventory::GetGoods() const
{
	TArray<const UItemType*> Goods;
	for (const auto& Stack : Stacks) if (Stack.Kind == EItemKind::Goods && Stack.Item && Stack.Count > 0) Goods.AddUnique(Stack.Item);
	return Goods;
}
