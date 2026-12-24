#include "HenhouseStation.h"

#include "AnimalSubsystem.h"
#include "BuildingCost.h"
#include "BuildingPayment.h"
#include "FarmerComponent.h"
#include "FarmItems.h"
#include "FeedStore.h"
#include "Incubator.h"
#include "ItemType.h"

#define LOCTEXT_NAMESPACE "HenhouseStation"


namespace HenhouseStationPrivate
{
	// A bigger house costs wood as well as gold.
	FStationOption MakeUpgrade(const UFarmerComponent& InFarmer, int32 InTier)
	{
		FStationOption Option;
		Option.Verb = EStationVerb::UpgradeHenhouse;
		Option.Money = BuildingCost::Gold(InTier);
		Option.Count = FAnimalYard::GetPlaces(InTier);
		Option.Label = LOCTEXT("UpgradeHouse", "Bigger henhouse");
		Option.Detail = FText::Format(LOCTEXT("UpgradeCost", "{0}g, {1} wood"), FText::AsNumber(Option.Money), FText::AsNumber(BuildingCost::Wood(InTier)));
		Option.bEnabled = BuildingPayment::CanPay(InFarmer, InTier);
		Option.Description = Option.bEnabled ? FText::Format(LOCTEXT("BuildDesc", "Room for {0} hens"), FText::AsNumber(Option.Count))
			: FText::Format(LOCTEXT("UpgradeMissing", "Room for {0} hens. Not enough: {1}"), FText::AsNumber(Option.Count), Option.Detail);
		return Option;
	}
}


namespace HenhouseStation
{
	FStationOption MakePaid(const UFarmerComponent& InFarmer, EStationVerb InVerb, int32 InPrice, const FText& InLabel, const FText& InDescription, const FText& InWhyNot)
	{
		FStationOption Option;
		Option.Verb = InVerb;
		Option.Money = InPrice;
		Option.Label = InLabel;
		Option.Detail = FText::Format(LOCTEXT("Money", "{0}g"), FText::AsNumber(InPrice));
		const auto bRich = InFarmer.GetMoney() >= InPrice;
		Option.bEnabled = bRich && InWhyNot.IsEmpty();
		Option.Description = !InWhyNot.IsEmpty() ? InWhyNot : bRich ? InDescription : LOCTEXT("TooPoor", "Not enough money");
		return Option;
	}

	bool Pay(const FStationContext& InContext, int32 InPrice, TFunctionRef<bool(FAnimalYard&)> InChange)
	{
		if (InContext.Farmer->GetMoney() < InPrice || !InContext.Animals->Change(InChange)) return false;
		return InContext.Farmer->TrySpend(InPrice);
	}

	FStationOption MakeFeed(const UFarmerComponent& InFarmer)
	{
		auto Option = MakePaid(InFarmer, EStationVerb::BuyFeed, FeedPrice * FeedPack, FText::Format(LOCTEXT("BuyFeed", "Feed x{0}"), FText::AsNumber(FeedPack)),
			LOCTEXT("BuyFeedDesc", "Every animal but the dog eats one a night"), FText::GetEmpty());
		Option.Count = FeedPack;
		return Option;
	}

	FText DescribeFeed(const FAnimalYard& InYard)
	{
		if (InYard.GetEaters() < 1) return FText::Format(LOCTEXT("Feed", "Feed {0}"), FText::AsNumber(InYard.Feed));
		return FText::Format(LOCTEXT("FeedDays", "Feed {0}, enough for {1} nights"), FText::AsNumber(InYard.Feed),
			FText::AsNumber(FeedStore::GetDaysLeft(InYard.Feed, InYard.GetEaters())));
	}

	TArray<FStationOption> GetOptions(const FStationContext& InContext)
	{
		using namespace HenhouseStationPrivate;

		if (!InContext.Farmer || !InContext.Animals) return {};
		const auto& Farmer = *InContext.Farmer;
		const auto& Yard = InContext.Animals->GetYard();

		if (!Yard.bBuilt)
		{
			return { MakePaid(Farmer, EStationVerb::BuildHenhouse, HousePrice, LOCTEXT("Build", "Build a henhouse"),
				FText::Format(LOCTEXT("BuildDesc", "Room for {0} hens"), FText::AsNumber(Yard.GetPlaces())), FText::GetEmpty()) };
		}

		TArray<FStationOption> Options;
		FStationOption Eggs;
		Eggs.Verb = EStationVerb::TakeEggs;
		Eggs.Count = Yard.Eggs;
		Eggs.bEnabled = Yard.Eggs > 0;
		Eggs.Label = LOCTEXT("TakeEggs", "Collect eggs");
		Eggs.Detail = Eggs.bEnabled ? FText::Format(LOCTEXT("Count", "x{0}"), FText::AsNumber(Yard.Eggs)) : FText::GetEmpty();
		Eggs.Description = Eggs.bEnabled ? LOCTEXT("TakeEggsDesc", "Take the eggs from the nest") : LOCTEXT("NoEggs", "No eggs in the nest");
		Options.Add(Eggs);

		Options.Add(MakeFeed(Farmer));

		const auto WhyNoHen = Yard.HasRoom() ? FText::GetEmpty() : LOCTEXT("HouseFull", "The henhouse is full");
		Options.Add(MakePaid(Farmer, EStationVerb::BuyHen, HenPrice, LOCTEXT("BuyHen", "Buy a hen"), LOCTEXT("BuyHenDesc", "Fed every night, it soon lays an egg a day"), WhyNoHen));

		if (Yard.Tier < FAnimalYard::MaxTier) Options.Add(MakeUpgrade(Farmer, Yard.Tier + 1));

		if (!Yard.bHasIncubator)
		{
			Options.Add(MakePaid(Farmer, EStationVerb::BuyIncubator, IncubatorPrice, LOCTEXT("BuyIncubator", "Buy an incubator"),
				LOCTEXT("BuyIncubatorDesc", "Hatches a chick from an egg"), FText::GetEmpty()));
			return Options;
		}

		const auto* Egg = FarmItems::GetEgg();
		const auto bHasEgg = Egg && Farmer.GetInventory().Has(FItemKey::OfGoods(Egg));
		FStationOption Place;
		Place.Verb = EStationVerb::PlaceEgg;
		Place.Label = LOCTEXT("PlaceEgg", "Hatch an egg");
		Place.bEnabled = !Yard.bEggInIncubator && bHasEgg;
		Place.Description = Yard.bEggInIncubator ? LOCTEXT("IncubatorBusy", "There is an egg in the incubator already")
			: bHasEgg ? LOCTEXT("PlaceEggDesc", "Put one egg in the incubator")
			: LOCTEXT("NoEggCarried", "You carry no egg");
		Options.Add(Place);
		return Options;
	}

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Animals) return;
		const auto& Yard = InContext.Animals->GetYard();
		auto& Lines = InOutDescription.Lines;
		if (!Yard.bBuilt)
		{
			Lines.Add(FText::Format(LOCTEXT("ForSale", "Build a henhouse, {0}g"), FText::AsNumber(HousePrice)));
			return;
		}

		const int32 Places = Yard.GetPlaces();
		Lines.Add(FText::Format(LOCTEXT("Hens", "Hens {0} / {1}"), FText::AsNumber(Yard.Hens.Num()), FText::AsNumber(Places)));
		Lines.Add(DescribeFeed(Yard));
		Lines.Add(FText::Format(LOCTEXT("Eggs", "Eggs {0}"), FText::AsNumber(Yard.Eggs)));
		if (!Yard.bEggInIncubator) return;

		const auto bReady = Incubator::IsReady(Yard.IncubatorEgg, Yard.IncubatorDay, InContext.Animals->GetDay());
		Lines.Add(bReady ? LOCTEXT("ChickWaits", "The egg in the incubator waits for a free place") : LOCTEXT("EggWarm", "An egg is in the incubator"));
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		using namespace HenhouseStationPrivate;

		if (!InContext.Farmer || !InContext.Animals) return false;
		const int32 Day = InContext.Animals->GetDay();
		switch (InOption.Verb)
		{
			case EStationVerb::BuildHenhouse: return Pay(InContext, HousePrice, [](FAnimalYard& InOutYard) { return InOutYard.Build(); });
			case EStationVerb::BuyFeed:       return Pay(InContext, FeedPrice * FeedPack, [](FAnimalYard& InOutYard) { return InOutYard.AddFeed(FeedPack); });
			case EStationVerb::BuyHen:        return Pay(InContext, HenPrice, [Day](FAnimalYard& InOutYard) { return InOutYard.AddHen(Day); });
			case EStationVerb::BuyIncubator:  return Pay(InContext, IncubatorPrice, [](FAnimalYard& InOutYard) { return InOutYard.AddIncubator(); });
			case EStationVerb::UpgradeHenhouse:
			{
				const int32 Tier = InContext.Animals->GetYard().Tier + 1;
				if (!BuildingPayment::CanPay(*InContext.Farmer, Tier) || !InContext.Animals->Change([](FAnimalYard& InOutYard) { return InOutYard.Upgrade(); })) return false;
				return BuildingPayment::Pay(*InContext.Farmer, Tier);
			}
			case EStationVerb::TakeEggs:
			{
				// Without the egg's asset they stay in the nest.
				const auto* Egg = FarmItems::GetEgg();
				if (!Egg) return false;
				int32 Taken = 0;
				InContext.Animals->Change([&Taken](FAnimalYard& InOutYard) { Taken = InOutYard.TakeEggs(); return Taken > 0; });
				if (Taken > 0) InContext.Farmer->AddItem(FItemKey::OfGoods(Egg), Taken);
				return Taken > 0;
			}
			case EStationVerb::PlaceEgg:
			{
				const auto* Egg = FarmItems::GetEgg();
				if (!Egg || !InContext.Farmer->GetInventory().Has(FItemKey::OfGoods(Egg))) return false;
				if (!InContext.Animals->Change([Day](FAnimalYard& InOutYard) { return InOutYard.PlaceEgg(EIncubatorEgg::Chicken, Day); })) return false;
				return InContext.Farmer->RemoveItem(FItemKey::OfGoods(Egg), 1);
			}
			default: return false;
		}
	}

	FText GetMessage(const FStationOption& InOption)
	{
		switch (InOption.Verb)
		{
			case EStationVerb::BuildHenhouse: return LOCTEXT("Built", "The henhouse is ready: buy a hen and some feed");
			case EStationVerb::UpgradeHenhouse: return FText::Format(LOCTEXT("Upgraded", "The henhouse has room for {0} hens now"), FText::AsNumber(InOption.Count));
			case EStationVerb::BuyFeed:       return FText::Format(LOCTEXT("FeedBought", "+{0} feed"), FText::AsNumber(InOption.Count));
			case EStationVerb::BuyHen:        return LOCTEXT("HenBought", "A new hen moves in");
			case EStationVerb::BuyIncubator:  return LOCTEXT("IncubatorBought", "The incubator is ready for an egg");
			case EStationVerb::TakeEggs:      return FText::Format(LOCTEXT("EggsTaken", "+{0} eggs"), FText::AsNumber(InOption.Count));
			case EStationVerb::PlaceEgg:      return LOCTEXT("EggPlaced", "The egg is in the incubator");
			default:                          return FText::GetEmpty();
		}
	}
}

#undef LOCTEXT_NAMESPACE
