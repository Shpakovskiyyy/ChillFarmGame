#include "FarmInventory.h"

#include "CropType.h"


int32 FFarmInventory::Count(EItemKind InKind, const UCropType* InCrop) const
{
	const FItemStack* Stack = Stacks.FindByPredicate([&](const FItemStack& S) { return S.IsItem(InKind, InCrop); });
	return Stack ? Stack->Count : 0;
}

int32 FFarmInventory::Add(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (!InCrop || InCount < 1) return Count(InKind, InCrop);

	FItemStack* Stack = Stacks.FindByPredicate([&](const FItemStack& S) { return S.IsItem(InKind, InCrop); });
	if (!Stack)
	{
		Stack = &Stacks.AddDefaulted_GetRef();
		Stack->Kind = InKind;
		Stack->Crop = InCrop;
	}
	Stack->Count += InCount;
	return Stack->Count;
}

bool FFarmInventory::Remove(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (InCount < 1) return true;

	const int32 Index = Stacks.IndexOfByPredicate([&](const FItemStack& S) { return S.IsItem(InKind, InCrop); });
	if (Index == INDEX_NONE || Stacks[Index].Count < InCount) return false;

	Stacks[Index].Count -= InCount;
	if (Stacks[Index].Count == 0) Stacks.RemoveAt(Index);
	return true;
}

TArray<const UCropType*> FFarmInventory::GetSeedCrops() const
{
	TArray<const UCropType*> Crops;
	for (const FItemStack& Stack : Stacks)
	{
		if (Stack.Kind == EItemKind::Seed && Stack.Crop && Stack.Count > 0) Crops.Add(Stack.Crop);
	}
	return Crops;
}
