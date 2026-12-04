#include "FarmSaveGame.h"

#include "CropType.h"


namespace FarmSave
{
	const UCropType* ResolveCrop(const FSoftObjectPath& InPath)
	{
		if (InPath.IsNull()) return nullptr;
		auto* Object = InPath.ResolveObject();
		if (!Object) Object = InPath.TryLoad();
		return Cast<UCropType>(Object);
	}

	void SaveItems(const FFarmInventory& InInventory, TArray<FSavedItemStack>& OutStacks)
	{
		OutStacks.Reset();
		for (const auto& Stack : InInventory.GetStacks())
		{
			if (!Stack.Crop || Stack.Count < 1) continue;

			auto& Saved = OutStacks.AddDefaulted_GetRef();
			Saved.Kind = Stack.Kind;
			Saved.Crop = FSoftObjectPath(Stack.Crop.Get());
			Saved.Count = Stack.Count;
		}
	}

	int32 LoadItems(const TArray<FSavedItemStack>& InStacks, FFarmInventory& OutInventory)
	{
		OutInventory.Reset();
		int32 Dropped = 0;
		for (const auto& Saved : InStacks)
		{
			const auto* Crop = ResolveCrop(Saved.Crop);
			if (!Crop)
			{
				++Dropped;
				continue;
			}
			OutInventory.Add(Saved.Kind, Crop, Saved.Count);
		}
		return Dropped;
	}
}
