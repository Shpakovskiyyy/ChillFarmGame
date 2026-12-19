#include "FarmInventory.h"

#include "CropType.h"
#include "StorageStacks.h"


int32 FFarmInventory::Count(EItemKind InKind, const UCropType* InCrop) const
{
	int32 Total = 0;
	for (const auto& Stack : Stacks) if (Stack.IsItem(InKind, InCrop)) Total += Stack.Count;
	return Total;
}

int32 FFarmInventory::Add(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (!InCrop || InCount < 1) return Count(InKind, InCrop);

	int32 Left = InCount;
	for (auto& Stack : Stacks)
	{
		if (!Stack.IsItem(InKind, InCrop)) continue;
		const auto Added = StorageStacks::Add(Stack.Count, Left);
		Stack.Count = Added.Count;
		Left = Added.Leftover;
	}
	while (Left > 0)
	{
		const auto Added = StorageStacks::Add(0, Left);
		auto& Stack = Stacks.AddDefaulted_GetRef();
		Stack.Kind = InKind;
		Stack.Crop = InCrop;
		Stack.Count = Added.Count;
		Left = Added.Leftover;
	}
	return Count(InKind, InCrop);
}

bool FFarmInventory::Remove(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (InCount < 1) return true;

	if (Count(InKind, InCrop) < InCount) return false;

	int32 Left = InCount;
	for (int32 Index = Stacks.Num() - 1; Index >= 0 && Left > 0; --Index)
	{
		if (!Stacks[Index].IsItem(InKind, InCrop)) continue;
		const int32 Taken = FMath::Min(Left, Stacks[Index].Count);
		Stacks[Index].Count -= Taken;
		Left -= Taken;
		if (Stacks[Index].Count == 0) Stacks.RemoveAt(Index);
	}
	return true;
}

TArray<const UCropType*> FFarmInventory::GetSeedCrops() const
{
	TArray<const UCropType*> Crops;
	for (const auto& Stack : Stacks)
	{
		if (Stack.Kind == EItemKind::Seed && Stack.Crop && Stack.Count > 0) Crops.AddUnique(Stack.Crop);
	}
	return Crops;
}
