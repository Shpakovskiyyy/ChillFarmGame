#include "JournalIcons.h"

#include "CropType.h"
#include "ItemType.h"
#include "WeatherRules.h"


namespace JournalIcons
{
	FJournalIcon Get(const FItemKey& InItem)
	{
		if (!InItem.IsValid()) return {};
		if (InItem.Kind == EItemKind::Seed) return { TEXT("Seeds"), InItem.Crop->GetCropId() };
		if (InItem.Kind == EItemKind::Preserves) return { TEXT("Preserves"), InItem.Crop->GetCropId() };
		if (InItem.Kind == EItemKind::Produce) return { InItem.Crop->GetCropId(), NAME_None };

		// Some goods differ only in how long they were kept: they share a drawing, and the name tells them apart.
		auto Id = InItem.Item->GetItemId().ToString();
		if (Id.StartsWith(TEXT("CiderAged"))) return { TEXT("Cider"), NAME_None };
		Id.RemoveFromStart(TEXT("Rich"));
		return { FName(*Id), NAME_None };
	}

	FName GetWeather(EWeatherType InType)
	{
		switch (InType)
		{
			case EWeatherType::Clear:  return TEXT("Clear");
			case EWeatherType::Cloudy: return TEXT("Cloudy");
			case EWeatherType::Rain:   return TEXT("Rain");
			case EWeatherType::Storm:  return TEXT("Storm");
			case EWeatherType::Snow:   return TEXT("Snow");
		}
		return NAME_None;
	}

	FName GetWork(int32 InVillager)
	{
		switch (InVillager)
		{
			case 0:  return TEXT("Preserves");
			case 1:  return TEXT("Seeds");
			case 2:  return TEXT("Pickaxe");
			case 3:  return TEXT("Wheat");
			case 4:  return TEXT("Wool");
			case 5:  return TEXT("WateringCan");
			default: return NAME_None;
		}
	}

	const TArray<FName>& GetAll()
	{
		static const TArray<FName> All = {
			TEXT("Carrot"), TEXT("Potato"), TEXT("Pea"), TEXT("Cabbage"), TEXT("Tomato"), TEXT("Corn"), TEXT("Bean"),
			TEXT("Pumpkin"), TEXT("Kale"), TEXT("Leek"), TEXT("Wheat"), TEXT("Seeds"), TEXT("Preserves"),
			TEXT("Wood"), TEXT("Stone"), TEXT("Honey"), TEXT("Compost"), TEXT("RottenCrop"), TEXT("Berries"),
			TEXT("Herbs"), TEXT("Mushroom"), TEXT("Sap"), TEXT("Crab"), TEXT("Apple"), TEXT("Pear"), TEXT("Clay"),
			TEXT("ClayPot"), TEXT("Quartz"), TEXT("Amethyst"), TEXT("Topaz"), TEXT("Diamond"),
			TEXT("Flour"), TEXT("Bread"), TEXT("DriedHerbs"), TEXT("DriedMushroom"), TEXT("Cider"), TEXT("Milk"),
			TEXT("Butter"), TEXT("CheeseGrade1"), TEXT("CheeseGrade2"), TEXT("CheeseGrade3"), TEXT("Wool"), TEXT("Cloth"),
			TEXT("Egg"), TEXT("Chub"), TEXT("Trout"), TEXT("SmokedChub"), TEXT("SmokedTrout"), TEXT("SmokedCrab"),
			TEXT("Fence"), TEXT("Gate"), TEXT("Campfire"), TEXT("Scarecrow"), TEXT("PreserveJar"), TEXT("RainBarrel"),
			TEXT("Beehive"), TEXT("CompostBin"), TEXT("SeedMaker"), TEXT("SapTap"), TEXT("CrabPot"), TEXT("AppleTree"),
			TEXT("PearTree"), TEXT("Mill"), TEXT("BreadOven"), TEXT("CiderPress"), TEXT("SmokeHouse"), TEXT("DryingRack"),
			TEXT("CiderCask"), TEXT("ButterChurn"), TEXT("CheeseShelf"), TEXT("Loom"), TEXT("LampPost"),
			TEXT("Sprinkler1"), TEXT("Sprinkler2"), TEXT("Sprinkler3"),
			TEXT("Hoe"), TEXT("WateringCan"), TEXT("Axe"), TEXT("Pickaxe"), TEXT("FishingRod"),
			Coin, Festival, Birthday, Compass, Moon,
			TEXT("Clear"), TEXT("Cloudy"), TEXT("Rain"), TEXT("Storm"), TEXT("Snow"),
			Notebook,
		};
		return All;
	}
}
