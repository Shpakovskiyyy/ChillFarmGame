#include "PlacedThings.h"

#include "Beehive.h"
#include "Campfire.h"
#include "CompostBin.h"
#include "CrabPot.h"
#include "CraftBook.h"
#include "CropType.h"
#include "FarmerComponent.h"
#include "FruitTree.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "MealEnergy.h"
#include "PlaceableSubsystem.h"
#include "PreserveJar.h"
#include "RainBarrel.h"
#include "SapTap.h"
#include "SeedMaker.h"
#include "TileMutation.h"
#include "Workshops.h"

#define LOCTEXT_NAMESPACE "PlacedThings"


namespace PlacedThingsPrivate
{
	// A fire with this much wood more. Returns how many fit.
	int32 AddWoodTo(FPlacedThing& InOutFire, int32 InWood)
	{
		FCampfire Fire;
		Fire.Fuel = InOutFire.Amount;
		const int32 Used = Fire.AddWood(InWood);
		InOutFire.Amount = Fire.Fuel;
		return Used;
	}

	int32 GetWoodThatFits(const FPlacedThing& InFire, int32 InWood)
	{
		auto Fire = InFire;
		return AddWoodTo(Fire, InWood);
	}

	FItemKey GetGoods(FName InId)
	{
		return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId));
	}

	FThingOption MakeOption(EThingVerb InVerb, const FText& InLabel, bool bInEnabled, const FText& InDescription, const FText& InWhyNot)
	{
		FThingOption Option;
		Option.Verb = InVerb;
		Option.Label = InLabel;
		Option.bEnabled = bInEnabled;
		Option.Description = bInEnabled ? InDescription : InWhyNot;
		return Option;
	}

	void AddBarrelOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		const auto bHasRoom = InFarmer.GetCanWater() < InFarmer.GetCanCapacity();
		auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::TakeWater, LOCTEXT("TakeWater", "Fill the can"), InThing.Amount > 0 && bHasRoom,
			LOCTEXT("TakeWaterDesc", "Draws rain water into the watering can"),
			bHasRoom ? LOCTEXT("BarrelEmpty", "The barrel is empty: rain fills it") : LOCTEXT("CanIsFull", "The can is already full")));
		Option.Detail = FText::Format(LOCTEXT("BarrelLevel", "{0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(RainBarrel::Capacity));
	}

	void AddJarOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		if (InThing.Crop)
		{
			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::TakePreserves, LOCTEXT("TakePreserves", "Take the preserves"),
				PlaceableRules::IsJarReady(InThing), LOCTEXT("TakePreservesDesc", "Ship them: worth more than the fresh crop"),
				FText::Format(LOCTEXT("JarNotReady", "Ready in {0} {0}|plural(one=night,other=nights)"), InThing.NightsLeft)));
			Option.Detail = InThing.Crop->DisplayName;
			return;
		}

		for (const auto* Crop : InFarmer.GetInventory().GetCrops(EItemKind::Produce))
		{
			if (Crop->bGrain) continue;
			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::FillJar, FText::Format(LOCTEXT("FillJar", "Preserve {0}"), Crop->DisplayName),
				Crop->SellPrice > 0, FText::Format(LOCTEXT("FillJarDesc", "Takes {0} nights, then sells for {1}g"), PreserveJar::Nights,
					PreserveJar::GetValue(Crop->SellPrice)),
				LOCTEXT("NotWorthPreserving", "Not worth preserving")));
			Option.Crop = Crop;
			Option.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(InFarmer.GetInventory().Count(EItemKind::Produce, Crop)));
		}
	}

	void AddFireOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		const int32 Wood = InFarmer.GetInventory().Count(GetGoods(UCraftBook::WoodId));
		const int32 Fits = GetWoodThatFits(InThing, Wood);
		const auto WhyNot = Wood < 1 ? LOCTEXT("NoWood", "No wood: fell a tree with the axe") : LOCTEXT("FireFull", "No more wood fits");
		OutOptions.Add(MakeOption(EThingVerb::AddWood, LOCTEXT("AddWood", "Add wood"), Fits > 0, LOCTEXT("AddWoodDesc", "One more wood on the fire"), WhyNot));

		auto& Fill = OutOptions.Add_GetRef(MakeOption(EThingVerb::FillFire, LOCTEXT("FillFire", "Fill up"), Fits > 0,
			LOCTEXT("FillFireDesc", "As much wood as fits"), WhyNot));
		Fill.Detail = FText::Format(LOCTEXT("WoodCount", "{0} wood"), FText::AsNumber(Fits));

		const auto bLit = PlaceableRules::IsFireLit(InThing);
		const auto bHungry = InFarmer.GetEnergy() < InFarmer.GetMaxEnergy();
		for (const auto* Crop : InFarmer.GetInventory().GetCrops(EItemKind::Produce))
		{
			const int32 Count = FMath::Min(InFarmer.GetInventory().Count(EItemKind::Produce, Crop), MealEnergy::MaxIngredients);
			auto& Cook = OutOptions.Add_GetRef(MakeOption(EThingVerb::Cook, FText::Format(LOCTEXT("Cook", "Cook {0}"), Crop->DisplayName), bLit && bHungry,
				LOCTEXT("CookDesc", "Eat it warm from the fire"),
				bLit ? LOCTEXT("NotHungry", "Not hungry: energy is full") : LOCTEXT("FireOut", "The fire is out: add wood")));
			Cook.Crop = Crop;
			Cook.Detail = FText::Format(LOCTEXT("CookDetail", "x{0}, +{1} energy"), FText::AsNumber(Count), FText::AsNumber(MealEnergy::Energy(Count, true)));
		}
	}

	void AddCompostOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		auto& Take = OutOptions.Add_GetRef(MakeOption(EThingVerb::TakeCompost, LOCTEXT("TakeCompost", "Take the compost"), InThing.Amount > 0,
			LOCTEXT("TakeCompostDesc", "Spread it on a field from the field's wheel"),
			LOCTEXT("NoCompost", "No compost yet: put in rotten or spare crops")));
		Take.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(InThing.Amount));

		const auto bRoom = InThing.Waiting < CompostBin::MaxWaiting;
		const auto Full = LOCTEXT("BinFull", "The bin is full");
		const int32 Rotten = InFarmer.GetInventory().Count(GetGoods(UCraftBook::RottenCropId));
		if (Rotten > 0)
		{
			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::AddRotten, LOCTEXT("AddRotten", "Add rotten crops"), bRoom,
				LOCTEXT("AddRottenDesc", "Three make one compost"), Full));
			Option.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(Rotten));
		}
		for (const auto* Crop : InFarmer.GetInventory().GetCrops(EItemKind::Produce))
		{
			const int32 Count = FMath::Min(InFarmer.GetInventory().Count(EItemKind::Produce, Crop), CompostBin::ItemsPerCompost);
			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::AddFresh, FText::Format(LOCTEXT("AddFresh", "Compost {0}"), Crop->DisplayName), bRoom,
				LOCTEXT("AddFreshDesc", "Three make one compost. The worst go first"), Full));
			Option.Crop = Crop;
			Option.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(Count));
		}
	}

	int32 GetSeedCount(EHarvestQuality InQuality)
	{
		return SeedMaker::Seeds(static_cast<int32>(InQuality));
	}

	void AddSeedOptions(const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		TArray<FItemKey> Offered;
		for (const auto& Stack : InFarmer.GetInventory().GetStacks())
		{
			const auto Item = Stack.GetKey();
			if (Item.Kind != EItemKind::Produce || Offered.Contains(Item)) continue;
			Offered.Add(Item);

			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::MakeSeeds, ItemRules::GetName(Item), true,
				FText::Format(LOCTEXT("MakeSeedsDesc", "One gives {0} {0}|plural(one=seed,other=seeds)"), GetSeedCount(Item.Quality)), FText::GetEmpty()));
			Option.Crop = Item.Crop;
			Option.Quality = Item.Quality;
			Option.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(InFarmer.GetInventory().Count(Item)));
		}
	}

	// Into the bin. Returns how many fit.
	int32 AddToBin(FPlacedThing& InOutThing, int32 InCount)
	{
		FCompostBin Bin = { InOutThing.Waiting, InOutThing.Amount, InOutThing.NightsWorked };
		const int32 Added = CompostBin::Add(Bin, InCount);
		InOutThing.Waiting = Bin.Waiting;
		return Added;
	}

	int32 GetCountThatFits(const FPlacedThing& InBin, int32 InCount)
	{
		auto Bin = InBin;
		return AddToBin(Bin, InCount);
	}

	// How much bait goes in now. A pot never needs more than it can hold crabs.
	int32 GetBaitThatFits(const FPlacedThing& InPot, const UFarmerComponent& InFarmer)
	{
		return FMath::Clamp(InFarmer.GetInventory().Count(GetGoods(UCraftBook::BerriesId)), 0, FMath::Max(0, CrabPot::PotCapacity - InPot.Waiting));
	}

	// Sap, crabs or fruit: take it when there is any.
	void AddTakeOption(const FPlacedThing& InThing, const FText& InWhyNot, int32 InMax, TArray<FThingOption>& OutOptions)
	{
		const auto* Goods = UPlaceableSubsystem::GetGoods(*InThing.Type);
		if (!Goods) return;
		auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::TakeGoods, FText::Format(LOCTEXT("TakeGoods", "Take: {0}"), Goods->DisplayName),
			InThing.Amount > 0, LOCTEXT("TakeGoodsDesc", "Into the backpack"), InWhyNot));
		Option.Detail = FText::Format(LOCTEXT("GoodsLevel", "{0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(InMax));
	}

	void AddPotOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		AddTakeOption(InThing, InThing.Waiting > 0 ? LOCTEXT("NoCrabsYet", "No crabs yet: look again tomorrow") : LOCTEXT("NoBait", "No bait in it: crabs want berries"),
			CrabPot::PotCapacity, OutOptions);

		const int32 Fits = GetBaitThatFits(InThing, InFarmer);
		auto& Bait = OutOptions.Add_GetRef(MakeOption(EThingVerb::AddBait, LOCTEXT("AddBait", "Add berries"), Fits > 0,
			LOCTEXT("AddBaitDesc", "One berry catches one crab a night"),
			InThing.Waiting >= CrabPot::PotCapacity ? LOCTEXT("BaitFull", "Enough bait in it") : LOCTEXT("NoBerries", "No berries: pick them off a bush")));
		Bait.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(Fits));
	}

	void AddMakeOption(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		const auto Job = Workshops::GetJob(InThing.Type->Kind, InFarmer.GetInventory());
		const auto Kind = InThing.Type->Kind;
		const auto Label = Kind == EPlaceableKind::Mill ? LOCTEXT("Grind", "Grind flour") : Kind == EPlaceableKind::BreadOven ? LOCTEXT("Bake", "Bake bread")
			: Kind == EPlaceableKind::ButterChurn ? LOCTEXT("Churn", "Churn butter") : LOCTEXT("Press", "Press cider");
		const auto Needs = Kind == EPlaceableKind::Mill ? LOCTEXT("GrindNeeds", "Three wheat make two flour")
			: Kind == EPlaceableKind::BreadOven ? LOCTEXT("BakeNeeds", "Two flour and one wood make a loaf")
			: Kind == EPlaceableKind::ButterChurn ? LOCTEXT("ChurnNeeds", "Three milk make one butter") : LOCTEXT("PressNeeds", "Five apples make a bottle");
		auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::MakeGoods, Label, Job.OutputCount > 0, Needs, Needs));
		if (Job.OutputCount > 0) Option.Detail = FText::Format(LOCTEXT("MakeDetail", "{0} into {1}"), FText::AsNumber(Job.InputCount), FText::AsNumber(Job.OutputCount));
	}

	// What waiting for the next step is worth, as far as the workshop's own rule says.
	FText DescribeWait(const FPlacedThing& InThing)
	{
		// A loom's load comes off as a whole.
		if (InThing.Type->Kind == EPlaceableKind::Loom) return FText::Format(LOCTEXT("LoomWait", "Woven in {0} {0}|plural(one=hour,other=hours)"), Workshops::GetHoursLeft(InThing, false));
		return FText::Format(LOCTEXT("WorkshopWait", "Better in {0} {0}|plural(one=hour,other=hours)"), Workshops::GetHoursLeft(InThing, false));
	}

	void AddLoadOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer, TArray<FThingOption>& OutOptions)
	{
		if (const auto Made = Workshops::GetResult(InThing); Made.Count > 0)
		{
			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::EmptyWorkshop, FText::Format(LOCTEXT("TakeGoods", "Take: {0}"), ItemRules::GetName(Made.Item)),
				true, Made.bFinished ? LOCTEXT("WorkshopDone", "As good as it gets") : DescribeWait(InThing), FText::GetEmpty()));
			Option.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(Made.Count));
			Option.bOnTap = Made.bFinished;
			return;
		}

		bool bAny = false;
		for (const auto& Input : Workshops::GetInputs(InThing.Type->Kind))
		{
			const int32 Count = FMath::Min(InFarmer.GetInventory().Count(Input), Workshops::MaxLoad);
			if (Count < 1) continue;
			bAny = true;
			auto& Option = OutOptions.Add_GetRef(MakeOption(EThingVerb::LoadGoods, FText::Format(LOCTEXT("LoadGoods", "Put in: {0}"), ItemRules::GetName(Input)), true,
				LOCTEXT("LoadGoodsDesc", "One kind at a time. It works by day and by night"), FText::GetEmpty()));
			Option.Item = Input.Item;
			Option.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(Count));
		}
		if (bAny) return;

		const auto Kind = InThing.Type->Kind;
		const auto WhyNot = Kind == EPlaceableKind::SmokeHouse ? LOCTEXT("NothingToSmoke", "Bring fish or crabs") : Kind == EPlaceableKind::DryingRack
			? LOCTEXT("NothingToDry", "Bring wild herbs or mushrooms") : Kind == EPlaceableKind::CheeseShelf ? LOCTEXT("NothingToRipen", "Bring milk")
			: Kind == EPlaceableKind::Loom ? LOCTEXT("NothingToWeave", "Bring wool") : LOCTEXT("NothingToAge", "Bring cider from the press");
		OutOptions.Add(MakeOption(EThingVerb::LoadGoods, LOCTEXT("LoadNothing", "Put in"), false, FText::GetEmpty(), WhyNot));
	}

	FTileChangeContext MakeContext(const UFarmerComponent& InFarmer, const TCHAR* InStep)
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = InStep;
		Context.Instigator = InFarmer.GetOwner();
		return Context;
	}
}


namespace PlacedThings
{
	TArray<FThingOption> GetOptions(const FPlacedThing& InThing, const UFarmerComponent& InFarmer)
	{
		using namespace PlacedThingsPrivate;

		TArray<FThingOption> Options;
		if (!InThing.Type) return Options;

		switch (InThing.Type->Kind)
		{
			case EPlaceableKind::RainBarrel:
				AddBarrelOptions(InThing, InFarmer, Options);
				break;
			case EPlaceableKind::Beehive:
			{
				auto& Option = Options.Add_GetRef(MakeOption(EThingVerb::TakeHoney, LOCTEXT("TakeHoney", "Take the honey"), InThing.Amount > 0,
					LOCTEXT("TakeHoneyDesc", "Sells well"), LOCTEXT("NoHoney", "No honey yet: bees want flowers, not rain or winter")));
				Option.Detail = FText::Format(LOCTEXT("HoneyLevel", "{0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(Beehive::Capacity));
				break;
			}
			case EPlaceableKind::PreserveJar:
				AddJarOptions(InThing, InFarmer, Options);
				break;
			case EPlaceableKind::Campfire:
				AddFireOptions(InThing, InFarmer, Options);
				break;
			case EPlaceableKind::CompostBin:
				AddCompostOptions(InThing, InFarmer, Options);
				break;
			case EPlaceableKind::SeedMaker:
				AddSeedOptions(InFarmer, Options);
				break;
			case EPlaceableKind::SapTap:
				AddTakeOption(InThing, LOCTEXT("NoSap", "No sap yet: the grown trees beside it give some every two nights"), SapTap::TankCapacity, Options);
				break;
			case EPlaceableKind::CrabPot:
				AddPotOptions(InThing, InFarmer, Options);
				break;
			case EPlaceableKind::FruitTree:
				AddTakeOption(InThing, InThing.NightsWorked < FruitTree::MatureAge ? LOCTEXT("TreeTooYoung", "Still growing") : LOCTEXT("NoFruit", "No fruit now"),
					FruitTree::MaxFruit, Options);
				break;
			case EPlaceableKind::Mill:
			case EPlaceableKind::BreadOven:
			case EPlaceableKind::CiderPress:
			case EPlaceableKind::ButterChurn:
				AddMakeOption(InThing, InFarmer, Options);
				break;
			case EPlaceableKind::SmokeHouse:
			case EPlaceableKind::DryingRack:
			case EPlaceableKind::CiderCask:
			case EPlaceableKind::CheeseShelf:
			case EPlaceableKind::Loom:
				AddLoadOptions(InThing, InFarmer, Options);
				break;
			default:
				break;
		}

		auto& PickUp = Options.AddDefaulted_GetRef();
		PickUp.Verb = EThingVerb::PickUp;
		PickUp.Label = LOCTEXT("PickUp", "Pick up");
		PickUp.Description = InThing.Type->Kind == EPlaceableKind::FruitTree
			? LOCTEXT("PickUpTreeDesc", "Dig it out. Planted again, it starts as a sapling")
			: LOCTEXT("PickUpDesc", "Back into the backpack, with what is in it except water and fuel");
		return Options;
	}

	const FThingOption* FindTapOption(TConstArrayView<FThingOption> InOptions)
	{
		// What takes one of several things: with more than one to choose, the wheel asks which.
		auto IsChoice = [](const FThingOption& InOption)
		{
			return InOption.Verb == EThingVerb::FillJar || InOption.Verb == EThingVerb::MakeSeeds || InOption.Verb == EThingVerb::LoadGoods;
		};
		int32 Choices = 0;
		for (const auto& Option : InOptions) if (IsChoice(Option)) ++Choices;

		const FThingOption* Blocked = nullptr;
		for (const auto& Option : InOptions)
		{
			if (Option.Verb == EThingVerb::PickUp || Option.Verb == EThingVerb::AddFresh || !Option.bOnTap || (IsChoice(Option) && Choices > 1)) continue;
			if (Option.bEnabled) return &Option;
			if (!Blocked) Blocked = &Option;
		}
		return Blocked;
	}

	FTileDescription Describe(const FPlacedThing& InThing)
	{
		FTileDescription Info;
		if (!InThing.Type) return Info;
		Info.Title = InThing.Type->DisplayName;

		switch (InThing.Type->Kind)
		{
			case EPlaceableKind::Sprinkler:
				Info.Lines.Add(LOCTEXT("SprinklerInfo", "Waters the fields around it every morning"));
				break;
			case EPlaceableKind::Scarecrow:
				Info.Lines.Add(LOCTEXT("ScarecrowInfo", "Keeps birds off the fields around it"));
				break;
			case EPlaceableKind::RainBarrel:
				Info.Lines.Add(FText::Format(LOCTEXT("BarrelInfo", "Water: {0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(RainBarrel::Capacity)));
				break;
			case EPlaceableKind::Beehive:
				Info.Lines.Add(FText::Format(LOCTEXT("HiveInfo", "Honey: {0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(Beehive::Capacity)));
				break;
			case EPlaceableKind::PreserveJar:
			{
				if (!InThing.Crop)
				{
					Info.Lines.Add(LOCTEXT("JarEmpty", "Empty: put in something you harvested"));
				}
				else if (PlaceableRules::IsJarReady(InThing))
				{
					Info.Lines.Add(FText::Format(LOCTEXT("JarReady", "{0}: ready"), InThing.Crop->DisplayName));
				}
				else
				{
					Info.Lines.Add(FText::Format(LOCTEXT("JarWorking", "{0}: ready in {1} {1}|plural(one=night,other=nights)"), InThing.Crop->DisplayName, InThing.NightsLeft));
				}
				break;
			}
			case EPlaceableKind::CompostBin:
				Info.Lines.Add(FText::Format(LOCTEXT("CompostInfo", "Compost: {0}. Crops rotting: {1} / {2}"), FText::AsNumber(InThing.Amount),
					FText::AsNumber(InThing.Waiting), FText::AsNumber(CompostBin::MaxWaiting)));
				break;
			case EPlaceableKind::SeedMaker:
				Info.Lines.Add(LOCTEXT("SeedMakerInfo", "Better crops give more seeds"));
				break;
			case EPlaceableKind::SapTap:
				Info.Lines.Add(FText::Format(LOCTEXT("SapInfo", "Sap: {0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(SapTap::TankCapacity)));
				break;
			case EPlaceableKind::CrabPot:
				Info.Lines.Add(FText::Format(LOCTEXT("PotInfo", "Crabs: {0} / {1}. Bait: {2}"), FText::AsNumber(InThing.Amount),
					FText::AsNumber(CrabPot::PotCapacity), FText::AsNumber(InThing.Waiting)));
				break;
			case EPlaceableKind::FruitTree:
			{
				const int32 Left = FruitTree::MatureAge - InThing.NightsWorked;
				Info.Lines.Add(Left > 0 ? FText::Format(LOCTEXT("TreeGrowing", "Bears fruit in {0} {0}|plural(one=night,other=nights) at the earliest"), Left)
					: FText::Format(LOCTEXT("TreeFruit", "Fruit: {0} / {1}"), FText::AsNumber(InThing.Amount), FText::AsNumber(FruitTree::MaxFruit)));
				TArray<FText> Seasons;
				for (const auto Season : InThing.Type->FruitSeasons) Seasons.Add(FarmCalendar::GetSeasonName(Season));
				if (!Seasons.IsEmpty()) Info.Lines.Add(FText::Format(LOCTEXT("TreeSeasons", "Fruit in: {0}"), FText::Join(LOCTEXT("SeasonSeparator", ", "), Seasons)));
				break;
			}
			case EPlaceableKind::Mill:
				Info.Lines.Add(LOCTEXT("MillInfo", "Three wheat make two flour"));
				break;
			case EPlaceableKind::BreadOven:
				Info.Lines.Add(LOCTEXT("OvenInfo", "Two flour and one wood make a loaf"));
				break;
			case EPlaceableKind::CiderPress:
				Info.Lines.Add(LOCTEXT("PressInfo", "Five apples make a bottle of cider"));
				break;
			case EPlaceableKind::ButterChurn:
				Info.Lines.Add(LOCTEXT("ChurnInfo", "Three milk make one butter"));
				break;
			case EPlaceableKind::LampPost:
				Info.Lines.Add(LOCTEXT("LampInfo", "Lights itself in the dark"));
				break;
			case EPlaceableKind::SmokeHouse:
			case EPlaceableKind::DryingRack:
			case EPlaceableKind::CiderCask:
			case EPlaceableKind::CheeseShelf:
			case EPlaceableKind::Loom:
			{
				const auto Made = Workshops::GetResult(InThing);
				if (Made.Count < 1)
				{
					Info.Lines.Add(LOCTEXT("WorkshopEmpty", "Empty"));
					break;
				}
				Info.Lines.Add(FText::Format(LOCTEXT("WorkshopHolds", "{0} x{1}"), ItemRules::GetName(Made.Item), FText::AsNumber(Made.Count)));
				Info.Lines.Add(Made.bFinished ? LOCTEXT("WorkshopDone", "As good as it gets") : PlacedThingsPrivate::DescribeWait(InThing));
				if (InThing.Type->Kind == EPlaceableKind::DryingRack && !Made.bFinished) Info.Lines.Add(LOCTEXT("RackRain", "Rain makes it slower"));
				break;
			}
			case EPlaceableKind::Campfire:
				Info.Lines.Add(PlaceableRules::IsFireLit(InThing)
					? FText::Format(LOCTEXT("FireInfo", "Burns for {0} more minutes"), FText::AsNumber(InThing.Amount))
					: LOCTEXT("FireInfoOut", "Not burning"));
				break;
			default:
				break;
		}
		return Info;
	}

	bool Do(const FThingOption& InOption, const FIntPoint& InTile, UPlaceableSubsystem& InPlaceables, UFarmerComponent& InFarmer, FText& OutMessage)
	{
		using namespace PlacedThingsPrivate;

		const auto* Thing = InPlaceables.FindThing(InTile);
		if (!Thing || !Thing->Type || !InOption.bEnabled) return false;
		const auto Kind = Thing->Type->Kind;

		// Only items are given or taken here once the thing is known to have or take them.
		switch (InOption.Verb)
		{
			case EThingVerb::TakeWater:
			{
				if (Kind != EPlaceableKind::RainBarrel) return false;
				int32 Poured = 0;
				InPlaceables.Change(InTile, [&InFarmer, &Poured](FPlacedThing& InOutBarrel)
				{
					Poured = InFarmer.AddCanWater(RainBarrel::Draw(InOutBarrel.Amount, InFarmer.GetCanCapacity() - InFarmer.GetCanWater()));
				});
				OutMessage = FText::Format(LOCTEXT("TookWater", "+{0} water"), FText::AsNumber(Poured));
				return Poured > 0;
			}
			case EThingVerb::TakeHoney:
			{
				const auto Honey = GetGoods(UCraftBook::HoneyId);
				const int32 Count = Thing->Amount;
				if (Kind != EPlaceableKind::Beehive || Count < 1 || !Honey.IsValid()) return false;

				InPlaceables.Change(InTile, [](FPlacedThing& InOutHive) { InOutHive.Amount = 0; });
				InFarmer.AddItem(Honey, Count);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(Count), ItemRules::GetName(Honey));
				return true;
			}
			case EThingVerb::TakePreserves:
			{
				if (!PlaceableRules::IsJarReady(*Thing)) return false;

				const auto Preserves = FItemKey::OfCrop(EItemKind::Preserves, Thing->Crop);
				InPlaceables.Change(InTile, [](FPlacedThing& InOutJar) { InOutJar.Crop = nullptr; InOutJar.NightsLeft = 0; });
				InFarmer.AddItem(Preserves, 1);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(1), ItemRules::GetName(Preserves));
				return true;
			}
			case EThingVerb::FillJar:
			{
				FPreserveJar Jar;
				Jar.bFull = Thing->Crop != nullptr;
				if (Kind != EPlaceableKind::PreserveJar || !InOption.Crop || !PreserveJar::Fill(Jar, InOption.Crop->SellPrice)) return false;
				if (!InFarmer.RemoveItem(EItemKind::Produce, InOption.Crop, 1)) return false;

				InPlaceables.Change(InTile, [&InOption, &Jar](FPlacedThing& InOutJar) { InOutJar.Crop = InOption.Crop; InOutJar.NightsLeft = Jar.NightsLeft; });
				OutMessage = FText::Format(LOCTEXT("FilledJar", "{0}: ready in {1} nights"), InOption.Crop->DisplayName, FText::AsNumber(Jar.NightsLeft));
				return true;
			}
			case EThingVerb::AddWood:
			case EThingVerb::FillFire:
			{
				if (Kind != EPlaceableKind::Campfire) return false;

				const auto Wood = GetGoods(UCraftBook::WoodId);
				const int32 Carried = InFarmer.GetInventory().Count(Wood);
				const int32 Used = GetWoodThatFits(*Thing, InOption.Verb == EThingVerb::AddWood ? FMath::Min(Carried, 1) : Carried);
				if (Used < 1 || !InFarmer.RemoveItem(Wood, Used)) return false;

				InPlaceables.Change(InTile, [Used](FPlacedThing& InOutFire) { AddWoodTo(InOutFire, Used); });
				OutMessage = FText::Format(LOCTEXT("FireBurns", "The fire burns for {0} minutes"), FText::AsNumber(InPlaceables.FindThing(InTile)->Amount));
				return true;
			}
			case EThingVerb::Cook:
			{
				const int32 Count = FMath::Min(InFarmer.GetInventory().Count(EItemKind::Produce, InOption.Crop), MealEnergy::MaxIngredients);
				if (!PlaceableRules::IsFireLit(*Thing) || Count < 1 || !InFarmer.RemoveItem(EItemKind::Produce, InOption.Crop, Count)) return false;

				const int32 Energy = MealEnergy::Energy(Count, true);
				InFarmer.ChangeEnergy(static_cast<float>(Energy));
				OutMessage = FText::Format(LOCTEXT("Ate", "A warm meal: +{0} energy"), FText::AsNumber(Energy));
				return true;
			}
			case EThingVerb::TakeCompost:
			{
				const auto Compost = GetGoods(UCraftBook::CompostId);
				const int32 Count = Thing->Amount;
				if (Kind != EPlaceableKind::CompostBin || Count < 1 || !Compost.IsValid()) return false;

				InPlaceables.Change(InTile, [](FPlacedThing& InOutBin) { InOutBin.Amount = 0; });
				InFarmer.AddItem(Compost, Count);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(Count), ItemRules::GetName(Compost));
				return true;
			}
			case EThingVerb::AddRotten:
			case EThingVerb::AddFresh:
			{
				if (Kind != EPlaceableKind::CompostBin) return false;

				const auto bRotten = InOption.Verb == EThingVerb::AddRotten;
				const auto Rotten = GetGoods(UCraftBook::RottenCropId);
				const int32 Carried = bRotten ? InFarmer.GetInventory().Count(Rotten)
					: FMath::Min(InFarmer.GetInventory().Count(EItemKind::Produce, InOption.Crop), CompostBin::ItemsPerCompost);
				const int32 Count = GetCountThatFits(*Thing, Carried);
				if (Count < 1 || !(bRotten ? InFarmer.RemoveItem(Rotten, Count) : InFarmer.RemoveItem(EItemKind::Produce, InOption.Crop, Count))) return false;

				InPlaceables.Change(InTile, [Count](FPlacedThing& InOutBin) { AddToBin(InOutBin, Count); });
				OutMessage = FText::Format(LOCTEXT("Composting", "{0} in the bin"), FText::AsNumber(InPlaceables.FindThing(InTile)->Waiting));
				return true;
			}
			case EThingVerb::MakeSeeds:
			{
				if (Kind != EPlaceableKind::SeedMaker || !InOption.Crop) return false;
				if (!InFarmer.RemoveItem(FItemKey::OfCrop(EItemKind::Produce, InOption.Crop, InOption.Quality), 1)) return false;

				const auto Seeds = FItemKey::OfCrop(EItemKind::Seed, InOption.Crop);
				const int32 Count = GetSeedCount(InOption.Quality);
				InFarmer.AddItem(Seeds, Count);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(Count), ItemRules::GetName(Seeds));
				return true;
			}
			case EThingVerb::TakeGoods:
			{
				if (Kind != EPlaceableKind::SapTap && Kind != EPlaceableKind::CrabPot && Kind != EPlaceableKind::FruitTree) return false;
				const auto Goods = FItemKey::OfGoods(UPlaceableSubsystem::GetGoods(*Thing->Type));
				const int32 Count = Thing->Amount;
				if (Count < 1 || !Goods.IsValid()) return false;

				InPlaceables.Change(InTile, [](FPlacedThing& InOutThing) { InOutThing.Amount = 0; });
				InFarmer.AddItem(Goods, Count);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(Count), ItemRules::GetName(Goods));
				return true;
			}
			case EThingVerb::AddBait:
			{
				const int32 Count = Kind == EPlaceableKind::CrabPot ? GetBaitThatFits(*Thing, InFarmer) : 0;
				if (Count < 1 || !InFarmer.RemoveItem(GetGoods(UCraftBook::BerriesId), Count)) return false;

				InPlaceables.Change(InTile, [Count](FPlacedThing& InOutPot) { InOutPot.Waiting += Count; });
				OutMessage = FText::Format(LOCTEXT("Baited", "Bait for {0} {0}|plural(one=night,other=nights)"), InPlaceables.FindThing(InTile)->Waiting);
				return true;
			}
			case EThingVerb::MakeGoods:
			{
				const auto Job = Workshops::GetJob(Kind, InFarmer.GetInventory());
				if (Job.OutputCount < 1) return false;
				const auto bTaken = Job.Input.Kind == EItemKind::Produce ? InFarmer.RemoveItem(EItemKind::Produce, Job.Input.Crop, Job.InputCount)
					: InFarmer.RemoveItem(Job.Input, Job.InputCount);
				if (!bTaken || (Job.Wood > 0 && !InFarmer.RemoveItem(GetGoods(UCraftBook::WoodId), Job.Wood))) return false;

				InFarmer.AddItem(Job.Output, Job.OutputCount);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(Job.OutputCount), ItemRules::GetName(Job.Output));
				return true;
			}
			case EThingVerb::LoadGoods:
			{
				const auto Input = FItemKey::OfGoods(InOption.Item);
				if (Workshops::GetResult(*Thing).Count > 0 || !Workshops::GetInputs(Kind).Contains(Input)) return false;
				const int32 Count = FMath::Min(InFarmer.GetInventory().Count(Input), Workshops::MaxLoad);
				if (Count < 1 || !InFarmer.RemoveItem(Input, Count)) return false;

				InPlaceables.Change(InTile, [&Input, Count](FPlacedThing& InOutThing)
				{
					InOutThing.Item = Input.Item;
					InOutThing.Waiting = Count;
					InOutThing.Amount = 0;
					InOutThing.MinutesWorked = 0;
				});
				OutMessage = DescribeWait(*InPlaceables.FindThing(InTile));
				return true;
			}
			case EThingVerb::EmptyWorkshop:
			{
				const auto Made = Workshops::GetResult(*Thing);
				if (Made.Count < 1) return false;

				InPlaceables.Change(InTile, [](FPlacedThing& InOutThing)
				{
					InOutThing.Item = nullptr;
					InOutThing.Waiting = 0;
					InOutThing.Amount = 0;
					InOutThing.MinutesWorked = 0;
				});
				InFarmer.AddItem(Made.Item, Made.Count);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(Made.Count), ItemRules::GetName(Made.Item));
				return true;
			}
			case EThingVerb::PickUp:
			{
				const auto Taken = InPlaceables.Remove(InTile, MakeContext(InFarmer, TEXT("PickUp")));
				if (!Taken.IsSet()) return false;

				FFarmInventory Items;
				UPlaceableSubsystem::AddAsItems(Taken.GetValue(), Items);
				for (const auto& Stack : Items.GetStacks()) InFarmer.AddItem(Stack.GetKey(), Stack.Count);
				OutMessage = FText::Format(LOCTEXT("TookItem", "+{0} {1}"), FText::AsNumber(1), Taken->Type->DisplayName);
				return true;
			}
		}
		return false;
	}

	bool Place(const UPlaceableType& InType, const FIntPoint& InTile, const FIntPoint& InFarmerTile, UPlaceableSubsystem& InPlaceables,
		UFarmerComponent& InFarmer)
	{
		const auto Item = FItemKey::OfGoods(&InType);
		if (!InFarmer.GetInventory().Has(Item)) return false;
		if (!InPlaceables.Place(InTile, InType, PlacedThingsPrivate::MakeContext(InFarmer, TEXT("Place")), InFarmerTile)) return false;
		InFarmer.RemoveItem(Item, 1);
		return true;
	}
}

#undef LOCTEXT_NAMESPACE
