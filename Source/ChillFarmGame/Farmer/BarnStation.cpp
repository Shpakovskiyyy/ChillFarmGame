#include "BarnStation.h"

#include "AnimalSubsystem.h"
#include "CraftBook.h"
#include "FarmerComponent.h"
#include "FeedStore.h"
#include "HenhouseStation.h"
#include "ItemType.h"

#define LOCTEXT_NAMESPACE "BarnStation"


namespace BarnStationPrivate
{
	// Collecting what waits: always free.
	FStationOption MakeCollect(EStationVerb InVerb, int32 InCount, const FText& InLabel, const FText& InDescription, const FText& InWhyNot)
	{
		FStationOption Option;
		Option.Verb = InVerb;
		Option.Count = InCount;
		Option.bEnabled = InCount > 0;
		Option.Label = InLabel;
		Option.Detail = Option.bEnabled ? FText::Format(LOCTEXT("Count", "x{0}"), FText::AsNumber(InCount)) : FText::GetEmpty();
		Option.Description = Option.bEnabled ? InDescription : InWhyNot;
		return Option;
	}

	// Moves what InTake takes out of the yard into the backpack. Without the goods in the book it stays where it is.
	bool Collect(const FStationContext& InContext, FName InGoods, TFunctionRef<int32(FAnimalYard&)> InTake)
	{
		const auto* Goods = UCraftBook::Get().FindItem(InGoods);
		if (!Goods) return false;
		int32 Taken = 0;
		InContext.Animals->Change([&Taken, &InTake](FAnimalYard& InOutYard) { Taken = InTake(InOutYard); return Taken > 0; });
		if (Taken > 0) InContext.Farmer->AddItem(FItemKey::OfGoods(Goods), Taken);
		return Taken > 0;
	}
}


namespace BarnStation
{
	TArray<FStationOption> GetOptions(const FStationContext& InContext)
	{
		using namespace BarnStationPrivate;
		using HenhouseStation::MakePaid;

		if (!InContext.Farmer || !InContext.Animals) return {};
		const auto& Farmer = *InContext.Farmer;
		const auto& Yard = InContext.Animals->GetYard();

		if (!Yard.bBarnBuilt)
		{
			return { MakePaid(Farmer, EStationVerb::BuildBarn, BarnPrice, LOCTEXT("Build", "Build a barn"),
				FText::Format(LOCTEXT("BuildDesc", "Room for {0} cows and sheep"), FText::AsNumber(FAnimalYard::HerdPlaces)), FText::GetEmpty()) };
		}

		TArray<FStationOption> Options;
		Options.Add(MakeCollect(EStationVerb::TakeMilk, Yard.Milk, LOCTEXT("TakeMilk", "Collect milk"), LOCTEXT("TakeMilkDesc", "Take the milk from the tank"),
			LOCTEXT("NoMilk", "No milk: a cow gives some every day it is fed")));
		Options.Add(MakeCollect(EStationVerb::ShearSheep, Yard.GetWool(), LOCTEXT("Shear", "Shear the sheep"), LOCTEXT("ShearDesc", "Every sheep whose fleece has grown"),
			LOCTEXT("NoWool", "No fleece is ready: a fed sheep needs six days")));
		Options.Add(HenhouseStation::MakeFeed(Farmer));

		const auto WhyNot = Yard.HasHerdRoom() ? FText::GetEmpty() : LOCTEXT("BarnFull", "The barn is full");
		Options.Add(MakePaid(Farmer, EStationVerb::BuyCow, CowPrice, LOCTEXT("BuyCow", "Buy a cow"), LOCTEXT("BuyCowDesc", "Milk every day it is fed, more when it is happy"), WhyNot));
		Options.Add(MakePaid(Farmer, EStationVerb::BuySheep, SheepPrice, LOCTEXT("BuySheep", "Buy a sheep"), LOCTEXT("BuySheepDesc", "Wool every six days when it is fed"), WhyNot));
		return Options;
	}

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Animals) return;
		const auto& Yard = InContext.Animals->GetYard();
		auto& Lines = InOutDescription.Lines;
		if (!Yard.bBarnBuilt)
		{
			Lines.Add(FText::Format(LOCTEXT("ForSale", "Build a barn, {0}g"), FText::AsNumber(BarnPrice)));
			return;
		}

		Lines.Add(FText::Format(LOCTEXT("Herd", "Cows {0}, sheep {1}, room for {2}"), FText::AsNumber(Yard.CountHerd(EHerdKind::Cow)),
			FText::AsNumber(Yard.CountHerd(EHerdKind::Sheep)), FText::AsNumber(FAnimalYard::HerdPlaces)));
		Lines.Add(HenhouseStation::DescribeFeed(Yard));
		Lines.Add(FText::Format(LOCTEXT("Milk", "Milk {0}"), FText::AsNumber(Yard.Milk)));
		Lines.Add(FText::Format(LOCTEXT("Wool", "Wool to shear {0}"), FText::AsNumber(Yard.GetWool())));
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		using namespace BarnStationPrivate;
		using HenhouseStation::Pay;

		if (!InContext.Farmer || !InContext.Animals) return false;
		const int32 Day = InContext.Animals->GetDay();
		switch (InOption.Verb)
		{
			case EStationVerb::BuildBarn: return Pay(InContext, BarnPrice, [](FAnimalYard& InOutYard) { return InOutYard.BuildBarn(); });
			case EStationVerb::BuyCow:    return Pay(InContext, CowPrice, [Day](FAnimalYard& InOutYard) { return InOutYard.AddToHerd(EHerdKind::Cow, Day); });
			case EStationVerb::BuySheep:  return Pay(InContext, SheepPrice, [Day](FAnimalYard& InOutYard) { return InOutYard.AddToHerd(EHerdKind::Sheep, Day); });
			case EStationVerb::TakeMilk:  return Collect(InContext, UCraftBook::MilkId, [](FAnimalYard& InOutYard) { return InOutYard.TakeMilk(); });
			case EStationVerb::ShearSheep: return Collect(InContext, UCraftBook::WoolId, [Day](FAnimalYard& InOutYard) { return InOutYard.Shear(Day); });
			default: return false;
		}
	}

	FText GetMessage(const FStationOption& InOption)
	{
		switch (InOption.Verb)
		{
			case EStationVerb::BuildBarn:  return LOCTEXT("Built", "The barn is ready: buy a cow or a sheep, and some feed");
			case EStationVerb::BuyCow:     return LOCTEXT("CowBought", "A cow moves in");
			case EStationVerb::BuySheep:   return LOCTEXT("SheepBought", "A sheep moves in");
			case EStationVerb::TakeMilk:   return FText::Format(LOCTEXT("MilkTaken", "+{0} milk"), FText::AsNumber(InOption.Count));
			case EStationVerb::ShearSheep: return FText::Format(LOCTEXT("WoolTaken", "+{0} wool"), FText::AsNumber(InOption.Count));
			default:                       return FText::GetEmpty();
		}
	}
}

#undef LOCTEXT_NAMESPACE
