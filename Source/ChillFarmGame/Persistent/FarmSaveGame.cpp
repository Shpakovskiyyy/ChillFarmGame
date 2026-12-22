#include "FarmSaveGame.h"

#include "CraftBook.h"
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

	const UItemType* ResolveItem(const FSoftObjectPath& InPath)
	{
		const auto* Item = Cast<UItemType>(FarmSaveGamePrivate::LoadAsset(InPath));
		if (!Item) return nullptr;

		// The book may have been replaced since, by one with the same item under the same id.
		const auto* Current = UCraftBook::Get().FindItem(Item->GetItemId());
		return Current ? Current : Item;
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
			Saved.Quality = Stack.Quality;
			Saved.Count = Stack.Count;
		}
	}

	int32 LoadItems(const TArray<FSavedItemStack>& InStacks, FFarmInventory& OutInventory)
	{
		OutInventory.Reset();
		int32 Dropped = 0;
		for (const auto& Saved : InStacks)
		{
			const FItemKey Item = { Saved.Kind, ResolveCrop(Saved.Crop), ResolveItem(Saved.Item), Saved.Quality };
			if (!Item.IsValid())
			{
				++Dropped;
				continue;
			}
			OutInventory.Add(Item, Saved.Count);
		}
		return Dropped;
	}
}
