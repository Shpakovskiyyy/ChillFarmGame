#include "FarmStation.h"

#include "AnimalSubsystem.h"
#include "AnimalWalk.h"
#include "ClockText.h"
#include "CraftingBench.h"
#include "CropBook.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "Experience.h"
#include "FarmCalendar.h"
#include "HenhouseStation.h"
#include "PlaceableType.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "Loan.h"
#include "ProfitPerDay.h"
#include "Savings.h"
#include "SeasonEnd.h"
#include "ShippingSubsystem.h"
#include "ShopPrice.h"
#include "ShopSale.h"
#include "ShopStock.h"
#include "ToolUpgrade.h"
#include "VillageLifeSubsystem.h"
#include "VillageSchedule.h"
#include "VillageStation.h"
#include "WeatherSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "FarmStation"


namespace FarmStationPrivate
{
	FText Money(int32 InAmount)
	{
		return FText::Format(LOCTEXT("Money", "{0}g"), FText::AsNumber(InAmount));
	}

	// A world without days is always on its first.
	int32 GetDay(const FStationContext& InContext)
	{
		return InContext.DayCycle ? InContext.DayCycle->GetDay() : 1;
	}

	bool IsShopOpen(const FStationContext& InContext)
	{
		// A stopped clock always shows the early morning, before any shop opens.
		if (!InContext.Hours || !InContext.DayCycle || UDayCycleSubsystem::GetDayLengthSeconds() <= 0.f) return true;
		return ShopHours::IsOpen(GetDay(InContext), FarmCalendar::ToClockHour(InContext.DayCycle->GetTimeOfDay01()), *InContext.Hours);
	}

	// When a closed shop opens again.
	FText DescribeOpening(const FStationContext& InContext)
	{
		const auto& Hours = *InContext.Hours;
		const int32 Day = GetDay(InContext);
		const auto Opens = FText::FromString(ClockText::Format(Hours.Open));
		const auto bLaterToday = ShopHours::GetWeekday(Day) != Hours.ClosedWeekday
			&& FarmCalendar::ToClockHour(InContext.DayCycle->GetTimeOfDay01()) < Hours.Open;
		return bLaterToday
			? FText::Format(LOCTEXT("OpensToday", "Closed: opens at {0}"), Opens)
			: FText::Format(LOCTEXT("OpensLater", "Closed: opens on day {0} at {1}"), FText::AsNumber(ShopHours::NextOpenDay(Day, Hours)), Opens);
	}

	bool IsInStock(const UCropType& InCrop, int32 InDay)
	{
		FShopItem Item;
		Item.Item = FName(*InCrop.GetPathName());
		Item.Price = InCrop.SeedPrice;
		if (!InCrop.Seasons.IsEmpty()) Item.SeasonMask = 0;
		for (const auto Season : InCrop.Seasons) Item.SeasonMask |= ShopStock::SeasonBit(Season);
		return !ShopStock::GetStock(MakeArrayView(&Item, 1), InDay).IsEmpty();
	}

	int32 GetSeedPrice(const UCropType& InCrop, const FStationContext& InContext)
	{
		return ShopPrice::Get(InCrop.SeedPrice, GetDay(InContext), InContext.SellerHearts);
	}

	FText DescribeSeed(const UCropType& InCrop, int32 InDay, int32 InPrice)
	{
		const int32 Days = InCrop.GetDaysToRipe();
		auto Text = FText::Format(LOCTEXT("BuyDesc", "Ripe in {0} watered days, sells for {1} each"), FText::AsNumber(Days), Money(InCrop.SellPrice));
		// The rule counts one harvest, which says too little about a crop that grows again.
		if (InCrop.RegrowStage == INDEX_NONE)
		{
			const auto OneDecimal = FNumberFormattingOptions().SetMaximumFractionalDigits(1);
			const auto Profit = ProfitPerDay::Get(InCrop.SellPrice * InCrop.HarvestYield, InPrice, Days);
			Text = FText::Format(LOCTEXT("BuyProfit", "{0}, about {1}g a day"), Text, FText::AsNumber(Profit, &OneDecimal));
		}

		// Tonight counts as the first night, so a crop has one night more than the days left.
		const auto NextSeason = FarmCalendar::GetSeason(InDay + SeasonEnd::DaysLeft(InDay) + 1);
		if (SeasonEnd::CanFinish(Days - 1, InDay) || InCrop.GrowsIn(NextSeason)) return Text;
		return FText::Format(LOCTEXT("BuyTooLate", "{0}. Not ripe before the season ends"), Text);
	}

	// A choice that only says why there is nothing to choose.
	FStationOption NothingToBuy(const FText& InLabel, const FText& InReason)
	{
		FStationOption Option;
		Option.Verb = EStationVerb::Buy;
		Option.bEnabled = false;
		Option.Label = InLabel;
		Option.Description = InReason;
		return Option;
	}

	TArray<FStationOption> ShippingBinOptions(const FStationContext& InContext)
	{
		TArray<FStationOption> Options;
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return Options;

		FFarmInventory Everything;
		// "Ship all" first, so a tap empties the pockets into the bin.
		auto& All = Options.AddDefaulted_GetRef();
		All.Verb = EStationVerb::ShipAll;
		All.Label = LOCTEXT("ShipAll", "Ship all");
		for (const auto& Stack : Farmer->GetInventory().GetStacks())
		{
			const auto Item = Stack.GetKey();
			if (!ItemRules::CanShip(Item)) continue;

			// One choice per item, however many stacks of it there are. ShipAll's own entry has no item.
			if (Options.ContainsByPredicate([&Item](const FStationOption& InOption) { return InOption.Item == Item; })) continue;

			const int32 Count = Farmer->GetInventory().Count(Item);
			const int32 Value = InContext.Shipping ? InContext.Shipping->GetShipValue(Item, Count) : 0;
			if (ItemRules::ShipsWithAll(Item))
			{
				Options[0].Count += Count;
				Everything.Add(Item, Count);
			}

			auto& One = Options.AddDefaulted_GetRef();
			One.Verb = EStationVerb::Ship;
			One.Crop = Stack.Crop;
			One.Item = Item;
			One.Count = Count;
			One.Money = Value;
			One.Label = ItemRules::GetName(Item);
			One.Detail = FText::Format(LOCTEXT("ShipDetail", "x{0}, {1}"), FText::AsNumber(Count), Money(Value));
			One.Description = FText::Format(LOCTEXT("ShipDesc", "Ship every {0}: paid overnight"), One.Label);
		}
		// The reference may have moved while stacks were added.
		auto& First = Options[0];
		// Not the sum of the single values: qualities of one crop share the market's price drop.
		First.Money = InContext.Shipping ? InContext.Shipping->GetShipValue(Everything) : 0;
		First.bEnabled = First.Count > 0;
		First.Detail = First.bEnabled ? Money(First.Money) : FText::GetEmpty();
		First.Description = First.bEnabled ? LOCTEXT("ShipAllDesc", "Ship all your produce: paid overnight") : LOCTEXT("NothingToShip", "Nothing to ship: harvest something first");
		return Options;
	}

	TArray<FStationOption> SeedStallOptions(TConstArrayView<const UCropType*> InSeeds, const FStationContext& InContext)
	{
		TArray<FStationOption> Options;
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return Options;
		if (!IsShopOpen(InContext)) return { NothingToBuy(LOCTEXT("Closed", "Closed"), DescribeOpening(InContext)) };

		const int32 Day = GetDay(InContext);
		for (const auto* Crop : InSeeds)
		{
			if (!Crop || !IsInStock(*Crop, Day)) continue;
			for (const int32 Count : { 1, 5 })
			{
				auto& Option = Options.AddDefaulted_GetRef();
				Option.Verb = EStationVerb::Buy;
				Option.Crop = Crop;
				Option.Count = Count;
				Option.Money = GetSeedPrice(*Crop, InContext) * Count;
				Option.bEnabled = Farmer->GetMoney() >= Option.Money;
				Option.Label = FText::Format(LOCTEXT("BuyLabel", "{0} x{1}"), Crop->DisplayName, FText::AsNumber(Count));
				Option.Detail = Money(Option.Money);
				Option.Description = Option.bEnabled ? DescribeSeed(*Crop, Day, GetSeedPrice(*Crop, InContext)) : LOCTEXT("TooPoor", "Not enough money");
			}
		}
		if (Options.IsEmpty()) Options.Add(NothingToBuy(LOCTEXT("NoStock", "Nothing today"), LOCTEXT("NoStockDesc", "No seeds for this season")));
		return Options;
	}

	TArray<FStationOption> BedOptions(const FStationContext& InContext)
	{
		FStationOption Sleep;
		Sleep.Verb = EStationVerb::Sleep;
		Sleep.bEnabled = InContext.DayCycle != nullptr;
		Sleep.Label = LOCTEXT("Sleep", "Sleep");
		Sleep.Detail = InContext.DayCycle ? FText::Format(LOCTEXT("SleepDetail", "End day {0}"), FText::AsNumber(InContext.DayCycle->GetDay())) : FText::GetEmpty();
		Sleep.Description = LOCTEXT("SleepDesc", "Sells the bin, gives energy back and saves. After midnight it gives less");
		return { Sleep };
	}

	FStationOption UpgradeOption(const UFarmerComponent& InFarmer, EFarmTool InTool)
	{
		FStationOption Option;
		Option.Verb = EStationVerb::Upgrade;
		Option.Tool = InTool;
		Option.Money = InFarmer.GetUpgradeCost(InTool);
		const auto bGathers = InTool == EFarmTool::Pickaxe || InTool == EFarmTool::Axe;
		Option.Label = InTool == EFarmTool::Hoe ? LOCTEXT("UpgradeHoe", "Better hoe")
			: InTool == EFarmTool::Pickaxe ? LOCTEXT("UpgradePickaxe", "Better pickaxe")
			: InTool == EFarmTool::Axe ? LOCTEXT("UpgradeAxe", "Better axe")
			: LOCTEXT("UpgradeCan", "Better can");
		Option.bEnabled = Option.Money > 0 && InFarmer.GetMoney() >= Option.Money;
		if (Option.Money <= 0)
		{
			Option.Description = LOCTEXT("BestTool", "Already the best there is");
			return Option;
		}

		Option.Detail = Money(Option.Money);
		const auto Tiles = FText::AsNumber(ToolUpgrade::GetTileCount(InFarmer.GetToolLevel(InTool) + 1));
		Option.Description = !Option.bEnabled ? LOCTEXT("TooPoorToUpgrade", "Not enough money")
			: InTool == EFarmTool::Pickaxe ? LOCTEXT("UpgradePickaxeDesc", "Breaks rocks in fewer hits")
			: bGathers ? LOCTEXT("UpgradeAxeDesc", "Fells trees in fewer hits")
			: InTool == EFarmTool::Hoe ? FText::Format(LOCTEXT("UpgradeHoeDesc", "Tills {0} tiles at once"), Tiles)
			: FText::Format(LOCTEXT("UpgradeCanDesc", "Waters {0} tiles at once"), Tiles);
		return Option;
	}

	FStationOption BackpackOption(const UFarmerComponent& InFarmer)
	{
		FStationOption Option;
		Option.Verb = EStationVerb::UpgradeBackpack;
		Option.Money = InFarmer.GetBackpackCost();
		Option.Label = LOCTEXT("UpgradeBackpack", "Bigger backpack");
		Option.bEnabled = Option.Money > 0 && InFarmer.GetMoney() >= Option.Money;
		Option.Detail = Option.Money > 0 ? Money(Option.Money) : FText::GetEmpty();
		Option.Description = Option.Money <= 0 ? LOCTEXT("BestBackpack", "Already the biggest there is")
			: Option.bEnabled ? LOCTEXT("UpgradeBackpackDesc", "Carry more before it slows you down")
			: LOCTEXT("TooPoorToUpgrade", "Not enough money");
		return Option;
	}

	FStationOption CraftOption(const UFarmerComponent& InFarmer, const FCraftRecipe& InRecipe)
	{
		FStationOption Option;
		Option.Verb = EStationVerb::Craft;
		Option.Recipe = InRecipe;
		Option.Count = InRecipe.OutputCount;
		Option.bEnabled = CraftingBench::CanCraft(InFarmer.GetInventory(), InRecipe);
		Option.Label = InRecipe.Output->DisplayName;
		Option.Detail = CraftingBench::DescribeNeeds(InFarmer.GetInventory(), InRecipe);
		Option.Description = Option.bEnabled
			? InRecipe.Output->IsA<UPlaceableType>() ? LOCTEXT("CraftDesc", "Make it, then pick it on the tool wheel to place it") : LOCTEXT("CraftGoodsDesc", "Make it to sell or give away")
			: FText::Format(LOCTEXT("CraftMissing", "Not enough: {0}"), Option.Detail);
		return Option;
	}

	TArray<FStationOption> WorkbenchOptions(const FStationContext& InContext)
	{
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return {};

		// The repair first: a tap never buys an upgrade.
		FStationOption Repair;
		Repair.Verb = EStationVerb::Repair;
		Repair.Money = Farmer->GetHoeWear().RepairCost();
		Repair.Label = LOCTEXT("Repair", "Repair hoe");
		Repair.bEnabled = Repair.Money > 0 && Farmer->GetMoney() >= Repair.Money;
		Repair.Detail = Repair.Money > 0 ? Money(Repair.Money) : FText::GetEmpty();
		Repair.Description = Repair.Money <= 0 ? LOCTEXT("NothingToRepair", "The hoe is as good as new")
			: Repair.bEnabled ? LOCTEXT("RepairDesc", "Makes the hoe as good as new")
			: LOCTEXT("TooPoorToRepair", "Not enough money to repair the hoe");
		TArray<FStationOption> Options = { Repair, UpgradeOption(*Farmer, EFarmTool::Hoe), UpgradeOption(*Farmer, EFarmTool::WateringCan),
			UpgradeOption(*Farmer, EFarmTool::Pickaxe), UpgradeOption(*Farmer, EFarmTool::Axe), BackpackOption(*Farmer) };
		for (const auto& Recipe : UCraftBook::Get().Recipes)
		{
			// Made from another thing for the ground, a better sprinkler: only with that one in the backpack, to keep the wheel short.
			const auto bMissesBase = Recipe.Needs.ContainsByPredicate([Farmer](const FCraftNeed& InNeed)
			{
				return InNeed.Item && InNeed.Item->IsA<UPlaceableType>() && !Farmer->GetInventory().Has(FItemKey::OfGoods(InNeed.Item));
			});
			if (Recipe.Output && !bMissesBase) Options.Add(CraftOption(*Farmer, Recipe));
		}
		return Options;
	}

	FStationOption BankOption(EStationVerb InVerb, int32 InAmount, const FText& InLabel, bool bInEnabled, const FText& InDescription)
	{
		FStationOption Option;
		Option.Verb = InVerb;
		Option.Money = InAmount;
		Option.Label = InLabel;
		Option.Detail = InAmount > 0 ? Money(InAmount) : FText::GetEmpty();
		Option.Description = InDescription;
		Option.bEnabled = bInEnabled;
		return Option;
	}

	TArray<FStationOption> BankOptions(const FStationContext& InContext)
	{
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return {};

		constexpr int32 SmallAmount = 100;
		const auto& Accounts = Farmer->GetAccounts();
		const int32 Gold = Accounts.Wallet.Gold;
		const auto bInDebt = Accounts.Debt > 0;
		TArray<FStationOption> Options;

		// Savings first: a tap never takes a loan.
		const auto SaveMore = bInDebt ? LOCTEXT("NoInterest", "Savings earn nothing while you have a debt")
			: FText::Format(LOCTEXT("InterestDesc", "Savings earn {0}% a night, {1} at most"), FText::AsNumber(Savings::DailyInterestPercent), Money(Savings::DailyInterestCap));
		const auto NotInWallet = LOCTEXT("NotInWallet", "You do not have that much");
		const auto Deposit = LOCTEXT("Deposit", "Deposit");
		Options.Add(BankOption(EStationVerb::Deposit, SmallAmount, Deposit, Gold >= SmallAmount, Gold >= SmallAmount ? SaveMore : NotInWallet));
		Options.Add(BankOption(EStationVerb::Deposit, Gold, LOCTEXT("DepositAll", "Deposit all"), Gold > 0, Gold > 0 ? SaveMore : NotInWallet));

		const auto TakeOut = LOCTEXT("WithdrawDesc", "Take it back, whenever you like");
		const auto NotSaved = LOCTEXT("NotSaved", "Your savings are smaller than that");
		const int32 Saved = Accounts.Savings;
		Options.Add(BankOption(EStationVerb::Withdraw, SmallAmount, LOCTEXT("Withdraw", "Withdraw"), Saved >= SmallAmount, Saved >= SmallAmount ? TakeOut : NotSaved));
		Options.Add(BankOption(EStationVerb::Withdraw, Saved, LOCTEXT("WithdrawAll", "Withdraw all"), Saved > 0, Saved > 0 ? TakeOut : LOCTEXT("NoSavings", "You have no savings")));

		for (const int32 Amount : { 1000, Loan::MaxAmount })
		{
			int32 Owed = 0;
			int32 Lent = 0;
			Loan::Borrow(Owed, Lent, Amount);
			Options.Add(BankOption(EStationVerb::Borrow, Amount, LOCTEXT("Borrow", "Borrow"), !bInDebt,
				bInDebt ? LOCTEXT("OneLoan", "Pay back your debt first") : FText::Format(LOCTEXT("BorrowDesc", "You pay back {0}, whenever you like"), Money(Owed))));
		}

		const int32 Payable = FMath::Min(Accounts.Debt, Gold);
		Options.Add(BankOption(EStationVerb::Repay, Payable, LOCTEXT("Repay", "Repay"), Payable > 0,
			!bInDebt ? LOCTEXT("NoDebt", "You have no debt") : Payable > 0 ? LOCTEXT("RepayDesc", "Pay back all you can") : LOCTEXT("NothingToRepay", "You have no money to pay back with")));
		return Options;
	}
}


namespace FarmStations
{
	FText GetName(EFarmStationKind InKind)
	{
		switch (InKind)
		{
			case EFarmStationKind::ShippingBin: return LOCTEXT("ShippingBin", "Shipping bin");
			case EFarmStationKind::SeedStall:   return LOCTEXT("SeedStall", "Seed stall");
			case EFarmStationKind::Bed:         return LOCTEXT("Bed", "Bed");
			case EFarmStationKind::Workbench:   return LOCTEXT("Workbench", "Workbench");
			case EFarmStationKind::Bank:        return LOCTEXT("Bank", "Bank");
			case EFarmStationKind::Henhouse:    return LOCTEXT("Henhouse", "Henhouse");
			case EFarmStationKind::Noticeboard: return LOCTEXT("Noticeboard", "Noticeboard");
			case EFarmStationKind::Villager:    return LOCTEXT("Villager", "Villager");
		}
		return FText::GetEmpty();
	}

	TArray<FStationOption> GetOptions(EFarmStationKind InKind, TConstArrayView<const UCropType*> InStallSeeds, const FStationContext& InContext)
	{
		using namespace FarmStationPrivate;
		switch (InKind)
		{
			case EFarmStationKind::ShippingBin: return ShippingBinOptions(InContext);
			case EFarmStationKind::SeedStall:   return SeedStallOptions(InStallSeeds, InContext);
			case EFarmStationKind::Bed:         return BedOptions(InContext);
			case EFarmStationKind::Workbench:   return WorkbenchOptions(InContext);
			case EFarmStationKind::Bank:        return BankOptions(InContext);
			case EFarmStationKind::Henhouse:    return HenhouseStation::GetOptions(InContext);
			case EFarmStationKind::Noticeboard: return VillageStation::GetBoardOptions(InContext);
			case EFarmStationKind::Villager:    return VillageStation::GetVillagerOptions(InContext);
		}
		return {};
	}

	FTileDescription Describe(EFarmStationKind InKind, const FStationContext& InContext)
	{
		using namespace FarmStationPrivate;

		FTileDescription Description;
		Description.Title = GetName(InKind);
		const auto* Farmer = InContext.Farmer;
		switch (InKind)
		{
			case EFarmStationKind::ShippingBin:
			{
				const int32 Value = InContext.Shipping ? InContext.Shipping->GetBinValue() : 0;
				Description.Lines.Add(Value > 0
					? FText::Format(LOCTEXT("BinValue", "In the bin: {0}, paid out overnight"), Money(Value))
					: LOCTEXT("BinEmpty", "The bin is empty"));
				break;
			}
			case EFarmStationKind::SeedStall:
				if (!IsShopOpen(InContext))
				{
					Description.Lines.Add(DescribeOpening(InContext));
				}
				else if (const int32 Percent = ShopSale::DiscountPercent(GetDay(InContext)))
				{
					Description.Lines.Add(FText::Format(LOCTEXT("SaleDay", "Sale today: {0}% off"), FText::AsNumber(Percent)));
				}
				break;
			case EFarmStationKind::Workbench:
				if (Farmer)
				{
					Description.Lines.Add(FText::Format(LOCTEXT("HoeWear", "Hoe {0} / {1}"),
						FText::AsNumber(Farmer->GetHoeWear().Durability), FText::AsNumber(Farmer->GetHoeWear().Max)));
				}
				break;
			case EFarmStationKind::Bank:
				if (!Farmer) break;
				Description.Lines.Add(FText::Format(LOCTEXT("BankSavings", "Savings: {0}"), Money(Farmer->GetAccounts().Savings)));
				Description.Lines.Add(FText::Format(LOCTEXT("BankDebt", "Debt: {0}"), Money(Farmer->GetAccounts().Debt)));
				Description.Lines.Add(FText::Format(LOCTEXT("BankIncome", "Earned this season: {0}"), Money(Farmer->GetAccounts().GetSeasonIncome(GetDay(InContext)))));
				Description.Lines.Add(FText::Format(LOCTEXT("BankTax", "Season tax so far: {0}"), Money(Farmer->GetAccounts().GetTaxSoFar(GetDay(InContext)))));
				break;
			case EFarmStationKind::Henhouse:
				HenhouseStation::Describe(InContext, Description);
				break;
			case EFarmStationKind::Noticeboard:
				VillageStation::DescribeBoard(InContext, Description);
				break;
			case EFarmStationKind::Villager:
				VillageStation::DescribeVillager(InContext, Description);
				break;
			case EFarmStationKind::Bed:
				if (InContext.DayCycle) Description.Lines.Add(FText::Format(LOCTEXT("BedDay", "Day {0}"), FText::AsNumber(InContext.DayCycle->GetDay())));
				if (Farmer)
				{
					Description.Lines.Add(FText::Format(LOCTEXT("BedEnergy", "Energy {0} / {1}"),
						FText::AsNumber(FMath::FloorToInt32(Farmer->GetEnergy())), FText::AsNumber(FMath::FloorToInt32(Farmer->GetMaxEnergy()))));
				}
				if (Farmer)
				{
					const int32 XpLeft = Experience::XpToNext(Farmer->GetXp());
					const auto Level = FText::AsNumber(Farmer->GetLevel());
					Description.Lines.Add(XpLeft > 0
						? FText::Format(LOCTEXT("BedLevel", "Level {0}, {1} experience to the next"), Level, FText::AsNumber(XpLeft))
						: FText::Format(LOCTEXT("BedMaxLevel", "Level {0}"), Level));
				}
				if (Farmer && SeasonEnd::DaysLeft(GetDay(InContext)) == 0)
				{
					// The night sells the bin before it takes the tax.
					const int32 Tax = Farmer->GetAccounts().GetTaxSoFar(GetDay(InContext), InContext.Shipping ? InContext.Shipping->GetBinValue() : 0);
					Description.Lines.Add(Tax > 0
						? FText::Format(LOCTEXT("BedTax", "The season ends tonight: {0} of tax"), Money(Tax))
						: LOCTEXT("BedNoTax", "The season ends tonight: no tax this time"));
				}
				// The forecast lives on the bed: it is what the farmer weighs before ending the day.
				if (InContext.Weather && InContext.Weather->HasSeed())
				{
					Description.Lines.Add(FText::Format(LOCTEXT("BedForecast", "Tomorrow: {0}"), WeatherRules::DescribeDay(InContext.Weather->GetTomorrow())));
					if (InContext.Weather->IsFrostTonight()) Description.Lines.Add(LOCTEXT("BedFrost", "Frost tonight"));
				}
				break;
		}
		if (Farmer && InKind != EFarmStationKind::Bed) Description.Lines.Add(FText::Format(LOCTEXT("Wallet", "Money: {0}"), Money(Farmer->GetMoney())));
		return Description;
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		auto* Farmer = InContext.Farmer;
		if (!Farmer || !InOption.bEnabled) return false;

		switch (InOption.Verb)
		{
			case EStationVerb::ShipAll:
			{
				if (!InContext.Shipping) return false;
				auto bShipped = false;
				// A copy: shipping removes the stacks being walked.
				const auto Stacks = Farmer->GetInventory().GetStacks();
				for (const auto& Stack : Stacks)
				{
					const auto Item = Stack.GetKey();
					if (!ItemRules::ShipsWithAll(Item)) continue;
					if (Farmer->RemoveItem(Item, Stack.Count)) bShipped |= InContext.Shipping->Ship(Item, Stack.Count);
				}
				return bShipped;
			}
			case EStationVerb::Ship:
			{
				if (!InContext.Shipping || !ItemRules::CanShip(InOption.Item) || !Farmer->RemoveItem(InOption.Item, InOption.Count)) return false;
				return InContext.Shipping->Ship(InOption.Item, InOption.Count);
			}
			case EStationVerb::Buy:
			{
				if (!InOption.Crop || InOption.Count < 1 || !Farmer->TrySpend(InOption.Money)) return false;
				Farmer->AddItem(EItemKind::Seed, InOption.Crop, InOption.Count);
				return true;
			}
			case EStationVerb::Sleep:
			{
				if (!InContext.DayCycle) return false;
				InContext.DayCycle->StartNextDay();
				return true;
			}
			case EStationVerb::Repair:  return Farmer->RepairHoe();
			case EStationVerb::Upgrade: return Farmer->UpgradeTool(InOption.Tool);
			case EStationVerb::UpgradeBackpack: return Farmer->UpgradeBackpack();
			case EStationVerb::Craft:   return CraftingBench::Craft(*Farmer, InOption.Recipe);
			case EStationVerb::Deposit:  return Farmer->Deposit(InOption.Money);
			case EStationVerb::Withdraw: return Farmer->Withdraw(InOption.Money);
			case EStationVerb::Borrow:   return Farmer->Borrow(InOption.Money);
			case EStationVerb::Repay:    return Farmer->Repay(InOption.Money) > 0;
			default:                    return VillageStation::IsVillageVerb(InOption.Verb) ? VillageStation::Do(InOption, InContext) : HenhouseStation::Do(InOption, InContext);
		}
	}
}


AFarmStation::AFarmStation()
{
	PrimaryActorTick.bCanEverTick = false;
	Hours = VillageSchedule::GetShopHours();

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Top = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Top"));
	RootComponent = Root;
	Body->SetupAttachment(Root);
	Top->SetupAttachment(Root);

	// Small and fixed: the player walks around them, navigation is left alone.
	for (UStaticMeshComponent* Mesh : { Body.Get(), Top.Get() })
	{
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
}

void AFarmStation::SetKind(EFarmStationKind InKind)
{
	Kind = InKind;
	BuildLook();
}

void AFarmStation::SetVillager(int32 InVillager)
{
	Villager = InVillager;
	SetKind(EFarmStationKind::Villager);
	Top->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Top->SetVisibility(false);
	// The mannequin is what is seen; this takes the clicks and stops nobody.
	Body->SetVisibility(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void AFarmStation::SetVillageStall(const FShopHours& InHours, bool bInFriendly)
{
	bKeepsHours = true;
	bFriendlySeller = bInFriendly;
	Hours = InHours;
	// Bigger than the stations on the farm, so paths go around it.
	for (UStaticMeshComponent* Mesh : { Body.Get(), Top.Get() }) Mesh->SetCanEverAffectNavigation(true);
	SetKind(EFarmStationKind::SeedStall);
}

bool AFarmStation::IsOpen() const
{
	return FarmStationPrivate::IsShopOpen(MakeContext(nullptr));
}

void AFarmStation::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildLook();
}

void AFarmStation::BeginPlay()
{
	Super::BeginPlay();

	if (auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>(); Animals && Kind == EFarmStationKind::Henhouse)
	{
		// Building it, or loading a farm that has one, turns the sign into the house.
		Animals->OnChanged.AddUObject(this, &AFarmStation::UpdateHenhouse);
	}
	if (Kind != EFarmStationKind::SeedStall) return;

	TArray<FSoftObjectPath> Paths;
	for (const auto* Crop : GetStallSeeds()) Crop->GetAssetPaths(Paths);
	if (!Paths.IsEmpty()) SeedArtHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
}

bool AFarmStation::IsHenhouseBuilt() const
{
	const auto* Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr;
	return Animals && Animals->GetYard().bBuilt;
}

void AFarmStation::UpdateHenhouse()
{
	if (bShowsHenhouse != IsHenhouseBuilt() || ShownHenhouseTier != GetHenhouseTier()) BuildLook();
}

int32 AFarmStation::GetHenhouseTier() const
{
	const auto* Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr;
	return Animals ? Animals->GetYard().Tier : 0;
}

TArray<const UCropType*> AFarmStation::GetStallSeeds() const
{
	TArray<const UCropType*> Seeds;
	for (const UCropType* Crop : StallSeeds) if (Crop) Seeds.Add(Crop);
	if (Seeds.IsEmpty()) Seeds.Append(UCropBook::Get().Crops);
	return Seeds;
}

FStationContext AFarmStation::MakeContext(UFarmerComponent* InFarmer) const
{
	FStationContext Context;
	Context.Farmer = InFarmer;
	Context.Shipping = GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr;
	Context.DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	Context.Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	if (Kind == EFarmStationKind::SeedStall && bKeepsHours) Context.Hours = Hours;
	Context.Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr;
	Context.Village = GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
	Context.Villager = Villager;
	if (bFriendlySeller && Context.Village) Context.SellerHearts = Context.Village->GetLife().GetHearts(VillageLife::SeedSeller);
	return Context;
}

void AFarmStation::BuildLook()
{
	// Placeholder shapes: the actor stands on the top of its tile, one tile (100 units) wide.
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto Shape = [this, ShapeMaterial](UStaticMeshComponent* InMesh, UStaticMesh* InShape, const FVector& InLocation, const FVector& InScale, const FLinearColor& InColor)
	{
		InMesh->SetStaticMesh(InShape);
		InMesh->SetRelativeLocation(InLocation);
		InMesh->SetRelativeScale3D(InScale);
		if (!ShapeMaterial) return;
		auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		InMesh->SetMaterial(0, Material);
	};

	// Both shapes hang off the root, so locations are in actor space (Z up from the tile's top). The
	// engine cube and cone are 100 units with their pivot in the middle.
	switch (Kind)
	{
		case EFarmStationKind::ShippingBin:
			Shape(Body, Cube, FVector(0.0, 0.0, 30.0), FVector(0.7, 0.7, 0.6), FLinearColor(0.45f, 0.28f, 0.12f));
			Shape(Top, Cube, FVector(0.0, 0.0, 64.0), FVector(0.76, 0.76, 0.1), FLinearColor(0.28f, 0.17f, 0.07f));
			break;
		case EFarmStationKind::SeedStall:
			Shape(Body, Cube, FVector(0.0, 0.0, 25.0), FVector(0.8, 0.6, 0.5), FLinearColor(0.62f, 0.42f, 0.2f));
			Shape(Top, Cone, FVector(0.0, 0.0, 100.0), FVector(1.0, 0.95, 0.5), FLinearColor(0.8f, 0.3f, 0.22f));
			break;
		case EFarmStationKind::Bed:
			Shape(Body, Cube, FVector(0.0, 0.0, 12.5), FVector(0.9, 0.6, 0.25), FLinearColor(0.25f, 0.42f, 0.72f));
			Shape(Top, Cube, FVector(29.0, 0.0, 28.0), FVector(0.22, 0.45, 0.1), FLinearColor(0.95f, 0.93f, 0.88f));
			break;
		case EFarmStationKind::Workbench:
			Shape(Body, Cube, FVector(0.0, 0.0, 27.5), FVector(0.8, 0.5, 0.55), FLinearColor(0.5f, 0.36f, 0.2f));
			Shape(Top, Cube, FVector(0.0, 0.0, 60.0), FVector(0.95, 0.65, 0.1), FLinearColor(0.35f, 0.37f, 0.4f));
			break;
		case EFarmStationKind::Bank:
			Shape(Body, Cube, FVector(0.0, 0.0, 45.0), FVector(0.7, 0.55, 0.9), FLinearColor(0.52f, 0.53f, 0.56f));
			Shape(Top, Cube, FVector(0.0, 0.0, 95.0), FVector(0.8, 0.65, 0.1), FLinearColor(0.85f, 0.62f, 0.15f));
			break;
		case EFarmStationKind::Henhouse:
			bShowsHenhouse = IsHenhouseBuilt();
			ShownHenhouseTier = GetHenhouseTier();
			if (bShowsHenhouse)
			{
				// The actor stands on the middle of the front row; the house covers the whole lot.
				constexpr auto Back = -50.0 * (HenhouseLot::Depth - 1);
				// The lot stays the same, so a bigger house is a higher one.
				const auto Height = 1.2 + 0.4 * ShownHenhouseTier;
				Shape(Body, Cube, FVector(0.0, Back, 50.0 * Height), FVector(2.6, 1.5, Height), FLinearColor(0.6f, 0.2f, 0.14f));
				Shape(Top, Cone, FVector(0.0, Back, 100.0 * Height + 45.0), FVector(3.0, 2.0, 0.9), FLinearColor(0.3f, 0.19f, 0.1f));
				break;
			}
			Shape(Body, Cube, FVector(0.0, 0.0, 35.0), FVector(0.1, 0.1, 0.7), FLinearColor(0.45f, 0.28f, 0.12f));
			Shape(Top, Cube, FVector(0.0, 0.0, 85.0), FVector(0.9, 0.1, 0.5), FLinearColor(0.75f, 0.58f, 0.34f));
			break;
		case EFarmStationKind::Noticeboard:
			Shape(Body, Cube, FVector(0.0, 0.0, 40.0), FVector(0.12, 0.12, 0.8), FLinearColor(0.35f, 0.21f, 0.09f));
			Shape(Top, Cube, FVector(0.0, 0.0, 115.0), FVector(0.12, 0.95, 0.75), FLinearColor(0.45f, 0.28f, 0.12f));
			break;
		case EFarmStationKind::Villager:
			// As tall as a person.
			Shape(Body, LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")), FVector(0.0, 0.0, 90.0), FVector(0.45, 0.45, 1.8), FLinearColor::White);
			break;
	}
}

#undef LOCTEXT_NAMESPACE
