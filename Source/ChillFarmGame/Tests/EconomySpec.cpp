// The economy wired into the farm: the night's money through the farmer component, what the morning summary says
// about it, and what a save keeps. The rules themselves have specs of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CraftBook.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "FarmSaveGame.h"
#include "FarmerTestWorld.h"
#include "FarmSaveSubsystem.h"
#include "FarmStation.h"
#include "ShippingSubsystem.h"
#include "TileWorldSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace EconomySpecPrivate
{
	UCropType* MakeCrop(int32 InSellPrice)
	{
		auto* Crop = NewObject<UCropType>();
		Crop->SellPrice = InSellPrice;
		return Crop;
	}

	bool HasLine(const TArray<FText>& InLines, const FString& InPart)
	{
		return InLines.ContainsByPredicate([&InPart](const FText& InLine) { return InLine.ToString().Contains(InPart); });
	}

	// A seed stall on any day at any hour, and a farmer with 100g.
	struct FStall
	{
		FStationContext Context;

		FStall()
		{
			Context.Farmer = NewObject<UFarmerComponent>();
			Context.DayCycle = NewObject<UDayCycleSubsystem>();
		}

		TArray<FStationOption> GetOptions(const UCropType* InCrop, int32 InDay, float InHour = 12.f) const
		{
			const auto DayPart = (InHour - FarmCalendar::DayStartHour) / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
			Context.DayCycle->RestoreTime(InDay, DayPart * UDayCycleSubsystem::GetDayLengthSeconds());
			const TArray<const UCropType*> Seeds = { InCrop };
			return FarmStations::GetOptions(EFarmStationKind::SeedStall, Seeds, Context);
		}
	};

	// A farm save with this farmer in it, written and read back like a slot.
	FSavedFarmer RoundTrip(const UFarmerComponent& InFarmer)
	{
		auto* Save = NewObject<UFarmSaveGame>();
		InFarmer.CaptureTo(Save->Farmer);
		TArray<uint8> Bytes;
		UGameplayStatics::SaveGameToMemory(Save, Bytes);
		const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
		return Loaded ? Loaded->Farmer : FSavedFarmer();
	}
}

using namespace EconomySpecPrivate;


BEGIN_DEFINE_SPEC(FEconomySpec, "ChillFarmGame.Farming.Economy", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FEconomySpec)

void FEconomySpec::Define()
{
	Describe("Earnings", [this]()
	{
		It("show a new milestone the morning after, once", [this]()
		{
			const auto* Crop = MakeCrop(1200);
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();

			Shipping->Ship(EItemKind::Produce, Crop, 1);
			Farmer->RunNight(3, Shipping);
			TestEq(*this, TEXT("On the ending day"), Farmer->GetAccounts().Ledger.TotalFor(3), 1200);
			TestEq(*this, TEXT("New"), Farmer->GetLastNight().NewMilestones, 1);
			TestTrue(TEXT("Said"), HasLine(Farmer->GetLastNight().GetLines(), TEXT("Milestone: 1,000g")));

			Shipping->Ship(EItemKind::Produce, Crop, 1);
			Farmer->RunNight(4, Shipping);
			TestEq(*this, TEXT("Total, 2% more on the second day in a row"), Farmer->GetLastNight().TotalEarned, 2424);
			TestFalse(TEXT("Not said again"), HasLine(Farmer->GetLastNight().GetLines(), TEXT("Milestone")));
		});

		It("say every milestone one night reached", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, MakeCrop(6000), 1);
			Farmer->RunNight(1, Shipping);
			const auto Lines = Farmer->GetLastNight().GetLines();
			TestTrue(TEXT("Both"), HasLine(Lines, TEXT("Milestone: 1,000g")) && HasLine(Lines, TEXT("Milestone: 5,000g")));
		});

		It("count only what was shipped", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(5000);
			Farmer->RunNight(1, nullptr);
			TestEq(*this, TEXT("Nothing earned"), Farmer->GetLastNight().TotalEarned, 0);
		});

		It("survive a save and load, sorted by day", [this]()
		{
			const auto* Crop = MakeCrop(100);
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			for (const int32 Day : { 5, 2, 9 })
			{
				Shipping->Ship(EItemKind::Produce, Crop, 1);
				Farmer->RunNight(Day, Shipping);
			}

			const auto Saved = RoundTrip(*Farmer);
			if (TestEq(*this, TEXT("Days"), Saved.Earnings.Num(), 3))
			{
				TestTrue(TEXT("Sorted"), Saved.Earnings[0].Day == 2 && Saved.Earnings[1].Day == 5 && Saved.Earnings[2].Day == 9);
			}
			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(Saved);
			TestEq(*this, TEXT("Day 5"), Loaded->GetAccounts().Ledger.TotalFor(5), 100);
			TestEq(*this, TEXT("In all, with the streak's 2 and 4"), Loaded->GetAccounts().Ledger.TotalBetween(1, 9), 306);
		});

		It("start empty from an older save, also when it is loaded in the middle of play", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, MakeCrop(100), 1);
			Farmer->RunNight(1, Shipping);

			Farmer->RestoreFrom(FSavedFarmer());
			TestEq(*this, TEXT("Forgotten"), Farmer->GetAccounts().Ledger.TotalBetween(1, 10), 0);
		});
	});

	Describe("The market", [this]()
	{
		It("pays what the bin and the wheel showed", [this]()
		{
			const auto* Crop = MakeCrop(25);
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			FStationContext Context;
			Context.Farmer = Farmer;
			Context.Shipping = Shipping;

			// 10 in the bin already: the next 20 are worth 24 and 23 each.
			Shipping->Ship(EItemKind::Produce, Crop, 10);
			Farmer->AddItem(EItemKind::Produce, Crop, 20);
			const auto Options = FarmStations::GetOptions(EFarmStationKind::ShippingBin, {}, Context);
			TestTrue(TEXT("Worth"), Options.Num() == 2 && Options[0].Money == 470 && Options[1].Money == 470);
			TestTrue(TEXT("Shipped"), FarmStations::Do(Options[0], Context));
			TestEq(*this, TEXT("Bin value"), Shipping->GetBinValue(), 720);

			const int32 Before = Farmer->GetMoney();
			Farmer->RunNight(1, Shipping);
			TestEq(*this, TEXT("Paid"), Farmer->GetMoney(), Before + 720);
			TestTrue(TEXT("Said"), HasLine(Farmer->GetLastNight().GetLines(), TEXT("720g")));
			TestEq(*this, TEXT("Remembered, less a day"), Shipping->GetRecentlySold().Count(EItemKind::Produce, Crop), 20);
		});

		It("recovers on quiet nights", [this]()
		{
			const auto* Crop = MakeCrop(25);
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			// More than one stack of it.
			Shipping->Ship(EItemKind::Produce, Crop, 130);
			Farmer->RunNight(1, Shipping);
			TestEq(*this, TEXT("Half price"), Shipping->GetShipValue(Crop, 1), 13);

			for (int32 Day = 2; Day <= 12; ++Day) Farmer->RunNight(Day, Shipping);
			TestEq(*this, TEXT("Almost"), Shipping->GetRecentlySold().Count(EItemKind::Produce, Crop), 10);
			Farmer->RunNight(13, Shipping);
			TestTrue(TEXT("Forgotten"), Shipping->GetRecentlySold().IsEmpty());
			TestEq(*this, TEXT("Full price"), Shipping->GetShipValue(Crop, 1), 25);
		});

		It("keeps a price of its own for each crop", [this]()
		{
			const auto* Carrot = MakeCrop(25);
			const auto* Bean = MakeCrop(40);
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, Carrot, 50);
			Shipping->SellAll();
			TestEq(*this, TEXT("Bean"), Shipping->GetShipValue(Bean, 1), 40);
			TestEq(*this, TEXT("Carrot"), Shipping->GetShipValue(Carrot, 1), 19);
		});

		It("remembers across a save and load, and forgets with an older save", [this]()
		{
			// A crop the save can find again: the placeholder, 25g.
			const auto* Crop = GetDefault<UCropType>();
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			const auto* SaveSystem = Test.World->GetSubsystem<UFarmSaveSubsystem>();
			auto* Shipping = Test.World->GetSubsystem<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, Crop, 30);
			Test.Farmer->RunNight(1, Shipping);
			Shipping->Ship(EItemKind::Produce, Crop, 4);

			auto* Save = NewObject<UFarmSaveGame>();
			SaveSystem->Capture(*Save);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Save, Bytes);
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;

			FFarmerTestWorld Fresh;
			Fresh.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			auto* FreshShipping = Fresh.World->GetSubsystem<UShippingSubsystem>();
			TestTrue(TEXT("Applied"), Fresh.World->GetSubsystem<UFarmSaveSubsystem>()->Apply(*Loaded));
			TestEq(*this, TEXT("Remembered"), FreshShipping->GetRecentlySold().Count(EItemKind::Produce, Crop), 20);
			TestEq(*this, TEXT("Same value"), FreshShipping->GetBinValue(), Shipping->GetBinValue());
			Fresh.Farmer->RunNight(2, FreshShipping);
			Fresh.Farmer->RunNight(3, FreshShipping);
			TestEq(*this, TEXT("Recovers"), FreshShipping->GetRecentlySold().Count(EItemKind::Produce, Crop), 4);

			auto* Older = NewObject<UFarmSaveGame>();
			SaveSystem->Capture(*Older);
			Older->RecentlySold.Reset();
			TestTrue(TEXT("Older applied"), Fresh.World->GetSubsystem<UFarmSaveSubsystem>()->Apply(*Older));
			TestTrue(TEXT("Full prices"), FreshShipping->GetRecentlySold().IsEmpty());
		});

		It("remembers goods and preserves apart from the crop they came from", [this]()
		{
			const auto* Crop = GetDefault<UCropType>();
			const auto Honey = FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::HoneyId));
			const auto Preserves = FItemKey::OfCrop(EItemKind::Preserves, Crop);
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			auto* Shipping = Test.World->GetSubsystem<UShippingSubsystem>();
			const int32 FullPrice = Shipping->GetShipValue(Honey, 1);
			const int32 CropPrice = Shipping->GetShipValue(Crop, 1);
			Shipping->Ship(Honey, 40);
			Shipping->Ship(Preserves, 15);
			const auto Payout = Shipping->SellAll();
			if (!TestEqual(TEXT("Two lines"), Payout.Sold.Num(), 2)) return;
			TestTrue(TEXT("Honey, then preserves"), Payout.Sold[0].Item == Honey && Payout.Sold[1].Item == Preserves);
			TestEq(*this, TEXT("The lines add up"), Payout.Sold[0].Gold + Payout.Sold[1].Gold, Payout.Total);
			TestTrue(TEXT("Flooded"), Shipping->GetShipValue(Honey, 1) < FullPrice);
			TestEq(*this, TEXT("The crop itself is not"), Shipping->GetShipValue(Crop, 1), CropPrice);

			auto* Save = NewObject<UFarmSaveGame>();
			Test.World->GetSubsystem<UFarmSaveSubsystem>()->Capture(*Save);
			Shipping->Restore({}, {});
			TestTrue(TEXT("Applied"), Test.World->GetSubsystem<UFarmSaveSubsystem>()->Apply(*Save));
			TestEq(*this, TEXT("Honey"), Shipping->GetRecentlySold().Count(Honey), 40);
			TestEq(*this, TEXT("Preserves"), Shipping->GetRecentlySold().Count(Preserves), 15);
			Shipping->RecoverMarket();
			TestEq(*this, TEXT("A day later"), Shipping->GetRecentlySold().Count(Honey), 30);
		});
	});

	Describe("The seed stall", [this]()
	{
		It("has a sale every seventh day", [this]()
		{
			const FStall Stall;
			const auto* Crop = MakeCrop(25);
			TestEq(*this, TEXT("Day 6"), Stall.GetOptions(Crop, 6)[0].Money, 10);
			const auto Options = Stall.GetOptions(Crop, 7);
			TestTrue(TEXT("Day 7"), Options.Num() == 2 && Options[0].Money == 8 && Options[1].Money == 40);
			TestTrue(TEXT("Says so"), HasLine(FarmStations::Describe(EFarmStationKind::SeedStall, Stall.Context).Lines, TEXT("20% off")));
			TestTrue(TEXT("Buys"), FarmStations::Do(Options[0], Stall.Context));
			TestEq(*this, TEXT("Paid"), Stall.Context.Farmer->GetMoney(), 92);
		});

		It("sells a crop only in its seasons", [this]()
		{
			const FStall Stall;
			auto* Crop = MakeCrop(25);
			Crop->Seasons = { EFarmSeason::Summer };
			const auto Spring = Stall.GetOptions(Crop, 1);
			TestTrue(TEXT("Nothing in spring, and it says why"), Spring.Num() == 1 && !Spring[0].bEnabled && !Spring[0].Description.IsEmpty());
			TestFalse(TEXT("Nothing to buy"), FarmStations::Do(Spring[0], Stall.Context));
			TestEq(*this, TEXT("Summer"), Stall.GetOptions(Crop, 29).Num(), 2);
		});

		It("warns only about seeds that cannot ripen in time", [this]()
		{
			const FStall Stall;
			auto* Crop = MakeCrop(25);
			Crop->Seasons = { EFarmSeason::Spring };
			const auto Warns = [&Stall, Crop](int32 InDay) { return Stall.GetOptions(Crop, InDay)[0].Description.ToString().Contains(TEXT("Not ripe")); };
			// Four nights: those of days 25 to 28 are enough.
			TestFalse(TEXT("Day 25"), Warns(25));
			TestTrue(TEXT("Day 26"), Warns(26));
			TestTrue(TEXT("It can still be bought"), Stall.GetOptions(Crop, 26)[0].bEnabled);
			Crop->Seasons.Add(EFarmSeason::Summer);
			TestFalse(TEXT("It grows on in summer"), Warns(26));
			Crop->Seasons.Reset();
			TestFalse(TEXT("It grows all year"), Warns(26));
		});

		It("shows gold a day, except for crops that grow again", [this]()
		{
			const FStall Stall;
			auto* Crop = MakeCrop(25);
			Crop->HarvestYield = 2;
			// 2 x 25 - 10 over 4 nights.
			TestTrue(TEXT("Once"), Stall.GetOptions(Crop, 1)[0].Description.ToString().Contains(TEXT("about 10g a day")));
			Crop->RegrowStage = 1;
			TestFalse(TEXT("Again and again"), Stall.GetOptions(Crop, 1)[0].Description.ToString().Contains(TEXT("a day")));
		});

		It("keeps a shop's hours, and the farm's own stall has none", [this]()
		{
			FStall Stall;
			const auto* Crop = MakeCrop(25);
			TestTrue(TEXT("The farm's stall at 18:00"), Stall.GetOptions(Crop, 1, 18.f)[0].bEnabled);

			Stall.Context.Hours = FShopHours();
			Stall.Context.Hours->ClosedWeekday = 2;
			TestTrue(TEXT("Open at 10:00"), Stall.GetOptions(Crop, 1, 10.f)[0].bEnabled);
			const auto Evening = Stall.GetOptions(Crop, 1, 18.f);
			TestTrue(TEXT("Closed at 18:00"), Evening.Num() == 1 && !Evening[0].bEnabled);
			TestTrue(TEXT("Opens tomorrow"), Evening[0].Description.ToString().Contains(TEXT("Spring 2, Year 1 at 9:00")));
			TestTrue(TEXT("Opens later today"), Stall.GetOptions(Crop, 1, 7.f)[0].Description.ToString().Contains(TEXT("opens at 9:00")));
			TestFalse(TEXT("Closed all of day 3"), Stall.GetOptions(Crop, 3, 10.f)[0].bEnabled);
			TestTrue(TEXT("Open on the sale day"), Stall.GetOptions(Crop, 7, 10.f)[0].bEnabled);
		});
	});

	Describe("The bank", [this]()
	{
		It("keeps savings, with interest, across nights and a load", [this]()
		{
			FStationContext Context;
			Context.Farmer = NewObject<UFarmerComponent>();
			Context.Farmer->AddMoney(1900);
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Bank, {}, Context);
			TestEq(*this, TEXT("Choices"), Options.Num(), 7);
			TestTrue(TEXT("A tap saves 100"), Options[0].Verb == EStationVerb::Deposit && Options[0].Money == 100 && Options[0].bEnabled);
			TestTrue(TEXT("Nothing to take out or pay back"), !Options[2].bEnabled && !Options[3].bEnabled && !Options[6].bEnabled);

			TestTrue(TEXT("Deposit all"), FarmStations::Do(Options[1], Context));
			Context.Farmer->RunNight(1, nullptr);
			TestEq(*this, TEXT("Interest"), Context.Farmer->GetLastNight().Interest, 20);
			TestTrue(TEXT("Said"), HasLine(Context.Farmer->GetLastNight().GetLines(), TEXT("Savings earned 20g")));

			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(RoundTrip(*Context.Farmer));
			TestEq(*this, TEXT("Wallet"), Loaded->GetMoney(), 0);
			TestEq(*this, TEXT("Savings"), Loaded->GetAccounts().Savings, 2020);
			TestTrue(TEXT("On the panel"), HasLine(FarmStations::Describe(EFarmStationKind::Bank, Context).Lines, TEXT("2,020g")));

			Context.Farmer = Loaded;
			TestTrue(TEXT("Withdraw all"), FarmStations::Do(FarmStations::GetOptions(EFarmStationKind::Bank, {}, Context)[3], Context));
			TestEq(*this, TEXT("Back in the wallet"), Loaded->GetMoney(), 2020);
		});

		It("lends once, and is paid back", [this]()
		{
			FStationContext Context;
			Context.Farmer = NewObject<UFarmerComponent>();
			TestTrue(TEXT("Borrow 1,000"), FarmStations::Do(FarmStations::GetOptions(EFarmStationKind::Bank, {}, Context)[4], Context));
			TestEq(*this, TEXT("Wallet"), Context.Farmer->GetMoney(), 1100);
			TestEq(*this, TEXT("Debt"), Context.Farmer->GetAccounts().Debt, 1100);

			const auto Options = FarmStations::GetOptions(EFarmStationKind::Bank, {}, Context);
			TestFalse(TEXT("No second loan"), Options[4].bEnabled || Options[5].bEnabled);
			TestFalse(TEXT("Not behind the wheel's back either"), Context.Farmer->Borrow(1000));

			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(RoundTrip(*Context.Farmer));
			TestEq(*this, TEXT("Debt after a load"), Loaded->GetAccounts().Debt, 1100);

			TestTrue(TEXT("Repay"), FarmStations::Do(Options[6], Context));
			TestEq(*this, TEXT("Debt paid"), Context.Farmer->GetAccounts().Debt, 0);
			TestEq(*this, TEXT("From the wallet"), Context.Farmer->GetMoney(), 0);
		});

		It("has nothing on an older save, whatever there was before", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->Borrow(1000);
			Farmer->Deposit(500);
			Farmer->RestoreFrom(FSavedFarmer());
			TestEq(*this, TEXT("Savings"), Farmer->GetAccounts().Savings, 0);
			TestEq(*this, TEXT("Debt"), Farmer->GetAccounts().Debt, 0);
		});
	});

	Describe("The season tax", [this]()
	{
		It("ends the season as the plan works it out", [this]()
		{
			const auto* Crop = MakeCrop(25);
			FSavedFarmer Saved;
			Saved.Money = 500;
			Saved.Savings = 2000;
			Saved.Earnings.Add({ 5, 2000 });
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, Crop, 30);

			FStationContext Context;
			Context.Farmer = NewObject<UFarmerComponent>();
			Context.Farmer->RestoreFrom(Saved);
			Context.Shipping = Shipping;
			Context.DayCycle = NewObject<UDayCycleSubsystem>();
			Context.DayCycle->RestoreTime(27, 0.f);
			TestFalse(TEXT("No warning the day before"), HasLine(FarmStations::Describe(EFarmStationKind::Bed, Context).Lines, TEXT("tax")));
			Context.DayCycle->RestoreTime(28, 0.f);
			TestTrue(TEXT("Warned on the last day"), HasLine(FarmStations::Describe(EFarmStationKind::Bed, Context).Lines, TEXT("172g of tax")));

			Context.Farmer->RunNight(28, Shipping);
			const auto& Night = Context.Farmer->GetLastNight();
			TestEq(*this, TEXT("Sold"), Night.Payout.Total, 720);
			TestEq(*this, TEXT("Interest"), Night.Interest, 20);
			TestEq(*this, TEXT("Tax"), Night.TaxPaid, 172);
			TestTrue(TEXT("Said"), HasLine(Night.GetLines(), TEXT("Season tax: 172g")));
			TestEq(*this, TEXT("Wallet"), Context.Farmer->GetMoney(), 1048);
			TestEq(*this, TEXT("Savings"), Context.Farmer->GetAccounts().Savings, 2020);
			TestEq(*this, TEXT("No milestone"), Night.NewMilestones, 0);
			TestEq(*this, TEXT("Market"), Shipping->GetRecentlySold().Count(EItemKind::Produce, Crop), 20);

			Context.Farmer->RunNight(29, Shipping);
			TestEq(*this, TEXT("Nothing the next night"), Night.TaxDue, 0);
		});

		It("forgives what the farmer does not have", [this]()
		{
			FSavedFarmer Saved;
			Saved.Money = 150;
			Saved.Earnings.Add({ 30, 6000 });
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->RestoreFrom(Saved);
			Farmer->RunNight(56, nullptr);
			TestEq(*this, TEXT("Left"), Farmer->GetMoney(), 100);
			TestEq(*this, TEXT("No debt"), Farmer->GetAccounts().Debt, 0);
			TestTrue(TEXT("Said"), HasLine(Farmer->GetLastNight().GetLines(), TEXT("50g of 600g")));
		});

		It("shows this season's income and tax at the bank", [this]()
		{
			FSavedFarmer Saved;
			Saved.Earnings = { { 28, 9000 }, { 29, 1500 } };
			FStationContext Context;
			Context.Farmer = NewObject<UFarmerComponent>();
			Context.Farmer->RestoreFrom(Saved);
			Context.DayCycle = NewObject<UDayCycleSubsystem>();
			Context.DayCycle->RestoreTime(30, 0.f);
			const auto Lines = FarmStations::Describe(EFarmStationKind::Bank, Context).Lines;
			TestTrue(TEXT("Income"), HasLine(Lines, TEXT("Earned this season: 1,500g")));
			TestTrue(TEXT("Tax"), HasLine(Lines, TEXT("tax so far: 50g")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
