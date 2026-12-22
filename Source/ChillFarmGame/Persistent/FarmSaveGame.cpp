#include "FarmSaveGame.h"

#include "CropType.h"
#include "ItemType.h"


namespace FarmSaveGamePrivate
{
	UObject* LoadAsset(const FSoftObjectPath& InPath)
	{
		if (InPath.IsNull()) return nullptr;
		auto* Object = InPath.ResolveObject();
		return Object ? Object : InPath.TryLoad();
	}
}


namespace FarmSave
{
	const UCropType* ResolveCrop(const FSoftObjectPath& InPath)
	{
		return Cast<UCropType>(FarmSaveGamePrivate::LoadAsset(InPath));
	}

	void SaveItems(const FFarmInventory& InInventory, TArray<FSavedItemStack>& OutStacks)
	{
		OutStacks.Reset();
		for (const auto& Stack : InInventory.GetStacks())
		{
			if (!Stack.GetKey().IsValid() || Stack.Count < 1) continue;

			auto& Saved = OutStacks.AddDefaulted_GetRef();
			Saved.Kind = Stack.Kind;
			Saved.Crop = FSoftObjectPath(Stack.Crop.Get());
			Saved.Item = FSoftObjectPath(Stack.Item.Get());
			Saved.Count = Stack.Count;
		}
	}

	int32 LoadItems(const TArray<FSavedItemStack>& InStacks, FFarmInventory& OutInventory)
	{
		OutInventory.Reset();
		int32 Dropped = 0;
		for (const auto& Saved : InStacks)
		{
			FItemKey Key;
			Key.Kind = Saved.Kind;
			Key.Crop = ResolveCrop(Saved.Crop);
			Key.Item = Cast<UItemType>(FarmSaveGamePrivate::LoadAsset(Saved.Item));
			if (!Key.IsValid())
			{
				++Dropped;
				continue;
			}
			OutInventory.Add(Key, Saved.Count);
		}
		return Dropped;
	}
}
