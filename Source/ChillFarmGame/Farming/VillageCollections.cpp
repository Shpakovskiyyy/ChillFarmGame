#include "VillageCollections.h"

#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "DeliveryRequest.h"
#include "FarmItems.h"
#include "FishType.h"
#include "ItemRules.h"
#include "VillageLife.h"

#define LOCTEXT_NAMESPACE "VillageCollections"


namespace VillageCollectionsPrivate
{
	// The chub lives in every biome's water, the trout does not.
	const TCHAR* const ChubId = TEXT("Chub");

	FItemKey FindPart(FName InId)
	{
		if (const auto* Crop = UCropBook::Get().FindCrop(InId)) return FItemKey::OfCrop(EItemKind::Produce, Crop);
		if (const auto* Item = UCraftBook::Get().FindItem(InId)) return FItemKey::OfGoods(Item);
		for (const UFishType* Fish : FarmItems::GetFish()) if (Fish->GetItemId() == InId) return FItemKey::OfGoods(Fish);
		return FItemKey();
	}
}


int32 FVillageCollection::GetTotal() const
{
	int32 Total = 0;
	for (const auto& Part : Parts) Total += Part.Count;
	return Total;
}


namespace VillageCollections
{
	FVillageCollection Get(EFarmSeason InSeason)
	{
		using namespace VillageCollectionsPrivate;

		FVillageCollection Collection;
		Collection.Season = InSeason;
		const auto Add = [&Collection](FName InId, int32 InCount)
		{
			const auto Item = FindPart(InId);
			if (!Item.IsValid()) return;
			Collection.Parts.Add({ InId, Item, InCount });
			Collection.Reward += DeliveryRequest::GetReward(ItemRules::GetSellPrice(Item), InCount);
		};

		switch (InSeason)
		{
			case EFarmSeason::Spring:
				Collection.Name = LOCTEXT("Spring", "Spring basket");
				Add(TEXT("Carrot"), 5);
				Add(TEXT("Pea"), 6);
				Add(UCraftBook::HerbsId, 4);
				Add(ChubId, 2);
				break;
			case EFarmSeason::Summer:
				Collection.Name = LOCTEXT("Summer", "Summer basket");
				Add(TEXT("Tomato"), 6);
				Add(TEXT("Corn"), 4);
				Add(UCraftBook::BerriesId, 12);
				Add(ChubId, 3);
				break;
			case EFarmSeason::Autumn:
				Collection.Name = LOCTEXT("Autumn", "Harvest basket");
				Add(TEXT("Pumpkin"), 3);
				Add(TEXT("Cabbage"), 4);
				Add(UCraftBook::MushroomId, 4);
				Add(UCraftBook::CrabId, 2);
				break;
			case EFarmSeason::Winter:
				Collection.Name = LOCTEXT("Winter", "Winter basket");
				Add(TEXT("Kale"), 6);
				Add(TEXT("Leek"), 5);
				Add(ChubId, 4);
				break;
		}
		return Collection;
	}

	FBundle MakeBundle(const FVillageCollection& InCollection, const FVillageLife& InLife)
	{
		FBundle Bundle;
		for (int32 Index = 0; Index < InCollection.Parts.Num(); ++Index)
		{
			const auto& Part = InCollection.Parts[Index];
			Bundle.Required.Add(Index, Part.Count);
			Bundle.Given.Add(Index, InLife.GetCollected(InCollection.Season, Part.Id));
		}
		return Bundle;
	}
}

#undef LOCTEXT_NAMESPACE
