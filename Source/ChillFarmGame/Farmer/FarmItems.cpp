#include "FarmItems.h"

#include "FishType.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarmItems, Log, All);


namespace FarmItemsPrivate
{
	template <typename T>
	const T* LoadItem(const TCHAR* InPath)
	{
		const auto* Item = LoadObject<T>(nullptr, InPath);
		if (!Item) UE_LOG(LogFarmItems, Warning, TEXT("No item asset '%s': run .claude/scripts/make_farm_items.py"), InPath);
		return Item;
	}
}


namespace FarmItems
{
	const UItemType* GetEgg()
	{
		return FarmItemsPrivate::LoadItem<UItemType>(TEXT("/Game/ChillFarmGame/Items/DA_Egg.DA_Egg"));
	}

	TArray<const UFishType*> GetFish()
	{
		TArray<const UFishType*> Fish;
		for (const auto* Path : { TEXT("/Game/ChillFarmGame/Items/DA_Chub.DA_Chub"), TEXT("/Game/ChillFarmGame/Items/DA_Trout.DA_Trout") })
		{
			if (const auto* Each = FarmItemsPrivate::LoadItem<UFishType>(Path)) Fish.Add(Each);
		}
		return Fish;
	}
}
