#include "JournalPages.h"

#include "Birthdays.h"
#include "CompassName.h"
#include "CountdownText.h"
#include "DistanceText.h"
#include "FarmAccounts.h"
#include "FarmerComponent.h"
#include "Festivals.h"
#include "FishLog.h"
#include "ItemCountText.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "MoneyText.h"
#include "MoonPhaseName.h"
#include "OrdinalText.h"
#include "PercentText.h"
#include "ProgressText.h"
#include "RomanText.h"
#include "ShortNumberText.h"
#include "SignedText.h"
#include "TemperatureText.h"
#include "TimeAgoText.h"
#include "VillageCollections.h"
#include "VillageLife.h"
#include "VillageSchedule.h"
#include "VillageStories.h"
#include "WeatherRules.h"
#include "WeightText.h"

#define LOCTEXT_NAMESPACE "JournalPages"


namespace JournalPagesPrivate
{
	constexpr float GramsPerKilogram = 1000.f;

	FString Weigh(float InKilograms)
	{
		return WeightText::Format(FMath::RoundToInt32(InKilograms * GramsPerKilogram));
	}

	FText GetQualityText(EHarvestQuality InQuality)
	{
		switch (InQuality)
		{
			case EHarvestQuality::Poor: return LOCTEXT("Poor", "Poor quality");
			case EHarvestQuality::Good: return LOCTEXT("Good", "Good quality");
			default:                    return LOCTEXT("Normal", "Normal quality");
		}
	}

	FText GetDirection(ECompassPoint InPoint)
	{
		switch (InPoint)
		{
			case ECompassPoint::East:      return LOCTEXT("East", "east");
			case ECompassPoint::SouthEast: return LOCTEXT("SouthEast", "south-east");
			case ECompassPoint::South:     return LOCTEXT("South", "south");
			case ECompassPoint::SouthWest: return LOCTEXT("SouthWest", "south-west");
			case ECompassPoint::West:      return LOCTEXT("West", "west");
			case ECompassPoint::NorthWest: return LOCTEXT("NorthWest", "north-west");
			case ECompassPoint::North:     return LOCTEXT("North", "north");
			case ECompassPoint::NorthEast: return LOCTEXT("NorthEast", "north-east");
		}
		return FText::GetEmpty();
	}

	// "In 5 days, on the 14th".
	FText DescribeComing(int32 InDay, int32 InDaysUntil)
	{
		if (InDaysUntil <= 0) return FText::FromString(CountdownText::Make(InDaysUntil));
		return FText::Format(LOCTEXT("Coming", "{0}, on the {1}"), FText::FromString(CountdownText::Make(InDaysUntil)),
			FText::FromString(OrdinalText::Format(FarmCalendar::GetDayOfSeason(InDay + InDaysUntil))));
	}

	FText Capitalized(const FText& InText)
	{
		auto Text = InText.ToString();
		if (!Text.IsEmpty()) Text[0] = FChar::ToUpper(Text[0]);
		return FText::FromString(Text);
	}

	// The next birthday in the village, today's included.
	FJournalNote MakeBirthday(int32 InDay, int32 InResidents)
	{
		for (int32 Ahead = 0; Ahead < FarmCalendar::DaysPerYear; ++Ahead)
		{
			for (int32 Villager = 0; Villager < InResidents; ++Villager)
			{
				if (!Birthdays::IsBirthday(Villager, InDay + Ahead)) continue;
				return { JournalIcons::Birthday, FText::Format(LOCTEXT("Birthday", "Birthday: {0}"), VillageLife::GetVillagerName(Villager)),
					DescribeComing(InDay, Ahead) };
			}
		}
		return {};
	}
}


namespace JournalPages
{
	using namespace JournalPagesPrivate;

	FText GetTitle(EJournalPage InPage)
	{
		switch (InPage)
		{
			case EJournalPage::Backpack: return LOCTEXT("Backpack", "Backpack");
			case EJournalPage::Calendar: return LOCTEXT("Calendar", "Calendar");
			case EJournalPage::Village:  return LOCTEXT("Village", "Village");
			case EJournalPage::FarmBook: return LOCTEXT("FarmBook", "Farm book");
			case EJournalPage::Map:      return LOCTEXT("Map", "Map");
		}
		return FText::GetEmpty();
	}

	EJournalPage Step(EJournalPage InPage, int32 InSteps)
	{
		const int32 Page = (static_cast<int32>(InPage) + InSteps) % NumPages;
		return static_cast<EJournalPage>((Page + NumPages) % NumPages);
	}

	FJournalBackpack MakeBackpack(const UFarmerComponent& InFarmer)
	{
		FJournalBackpack Page;
		for (const auto& Stack : InFarmer.GetInventory().GetStacks())
		{
			const auto Key = Stack.GetKey();
			auto& Item = Page.Items.AddDefaulted_GetRef();
			Item.Icon = JournalIcons::Get(Key);
			// The quality has a line of its own.
			Item.Name = ItemRules::GetName(Key.WithQuality(EHarvestQuality::Normal));
			Item.Count = ItemCountText::Format(Stack.Count);
			if (Key.Kind == EItemKind::Produce) Item.Quality = GetQualityText(Key.Quality);
			Item.Price = ItemRules::GetSellPrice(Key);
			Item.Weight = Weigh(InFarmer.GetItemWeight(Key));
		}

		const auto Load = InFarmer.GetCarriedLoad();
		const auto Capacity = InFarmer.GetCarryCapacity();
		Page.Load = FString::Printf(TEXT("%s of %s"), *Weigh(Load), *Weigh(Capacity));
		Page.LoadShare = Capacity > 0.f ? FMath::Clamp(Load / Capacity, 0.f, 1.f) : 0.f;
		Page.LoadPercent = PercentText::Format(Page.LoadShare);
		Page.Money = MoneyText::Format(InFarmer.GetMoney());
		return Page;
	}

	FJournalCalendar MakeCalendar(int32 InDay, float InTimeOfDay01, const FCalendarWeather* InWeather, int32 InResidents)
	{
		const int32 Day = FMath::Max(InDay, 1);
		const int32 Today = FarmCalendar::GetDayOfSeason(Day);

		FJournalCalendar Page;
		Page.Title = FText::Format(LOCTEXT("SeasonYear", "{0}, Year {1}"), FarmCalendar::GetSeasonName(FarmCalendar::GetSeason(Day)),
			FText::AsNumber(FarmCalendar::GetYear(Day)));
		for (int32 DayOfSeason = 1; DayOfSeason <= FarmCalendar::DaysPerSeason; ++DayOfSeason)
		{
			const int32 Each = Day - Today + DayOfSeason;
			auto& Cell = Page.Days.AddDefaulted_GetRef();
			Cell.bToday = Each == Day;
			Cell.bPast = Each < Day;
			Cell.bFestival = !Festivals::GetName(Each).IsEmpty();
			for (int32 Villager = 0; Villager < InResidents; ++Villager) Cell.bBirthday |= Birthdays::IsBirthday(Villager, Each);
		}

		if (InWeather)
		{
			Page.Notes.Add({ JournalIcons::GetWeather(InWeather->Today.Type), LOCTEXT("Today", "Today"),
				FText::Format(LOCTEXT("TodayWeather", "{0}, {1}"), WeatherRules::DescribeDay(InWeather->Today),
					FText::FromString(TemperatureText::Format(InWeather->Celsius))) });
			Page.Notes.Add({ JournalIcons::GetWeather(InWeather->Tomorrow.Type), LOCTEXT("Tomorrow", "Tomorrow"),
				WeatherRules::DescribeDay(InWeather->Tomorrow) });
		}

		const auto Phase = FarmCalendar::GetMoonPhase01(Day, InTimeOfDay01);
		Page.Notes.Add({ JournalIcons::Moon, LOCTEXT("Moon", "Tonight's moon"),
			Capitalized(MoonPhaseNames::GetText(MoonPhaseNames::Get(Phase))), Phase });

		const int32 UntilFestival = Festivals::GetDaysUntilNext(Day);
		Page.Notes.Add({ JournalIcons::Festival, FText::FromString(Festivals::GetName(Day + UntilFestival)), DescribeComing(Day, UntilFestival) });
		Page.Notes.Add(MakeBirthday(Day, InResidents));
		return Page;
	}

	FJournalVillage MakeVillage(const FVillageLife& InLife, int32 InSeed, int32 InDay)
	{
		const auto Folk = VillageStories::GetPeople(InSeed, InLife.Stories, InLife.Residents);
		FJournalVillage Page;
		for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
		{
			// 0 until the first talk.
			const int32 LastTalk = InLife.GetFriend(Villager).LastTalkDay;
			Page.Friends.Add({ JournalIcons::GetWork(Villager), Folk.People[Villager].Name, VillageLife::GetVillagerName(Villager).ToLower(), InLife.GetHearts(Villager),
				LastTalk > 0 ? FText::Format(LOCTEXT("Talked", "Talked {0}"), FText::FromString(TimeAgoText::Format(InDay - LastTalk)))
					: LOCTEXT("NeverTalked", "You have not talked yet") });
		}

		const auto Basket = VillageCollections::Get(FarmCalendar::GetSeason(InDay));
		Page.BasketName = Basket.Name;
		Page.bBasketDone = InLife.IsCollectionDone(Basket.Season);
		for (const auto& Part : Basket.Parts)
		{
			const int32 Given = Page.bBasketDone ? Part.Count : InLife.GetCollected(Basket.Season, Part.Id);
			auto& Wish = Page.Basket.AddDefaulted_GetRef();
			Wish.Icon = JournalIcons::Get(Part.Item);
			Wish.Name = ItemRules::GetName(Part.Item);
			Wish.Progress = ProgressText::Format(Given, Part.Count);
			Wish.bDone = Given >= Part.Count;
		}

		for (const auto& Order : VillageLife::GetOrders(InSeed, InDay, InLife.GetRank()))
		{
			auto& Wish = Page.Orders.AddDefaulted_GetRef();
			Wish.Icon = JournalIcons::Get(Order.Item);
			Wish.Name = ItemRules::GetName(Order.Item);
			Wish.Progress = FString::FromInt(Order.Count);
			Wish.bDone = InLife.IsFilled(Order.Slot, InDay);
			Wish.Reward = Order.Reward;
			Wish.Due = CountdownText::Make(Order.LastDay - InDay);
		}
		return Page;
	}

	FJournalFarmBook MakeFarmBook(const UFarmerComponent& InFarmer, int32 InDay, int32 InBinValue)
	{
		static const TCHAR* const DayLetters[DaysPerWeek] = { TEXT("M"), TEXT("T"), TEXT("W"), TEXT("T"), TEXT("F"), TEXT("S"), TEXT("S") };

		const auto& Accounts = InFarmer.GetAccounts();
		const int32 DayOfSeason = FarmCalendar::GetDayOfSeason(InDay);
		const int32 Monday = InDay - (DayOfSeason - 1) % DaysPerWeek;

		FJournalFarmBook Page;
		for (int32 Weekday = 0; Weekday < DaysPerWeek; ++Weekday)
		{
			const int32 Each = Monday + Weekday;
			auto& Bar = Page.Week.AddDefaulted_GetRef();
			Bar.Day = DayLetters[Weekday];
			Bar.bToday = Each == InDay;
			Bar.Money = Bar.bToday ? InBinValue : Accounts.Ledger.TotalFor(Each);
			if (Bar.Money > 0) Bar.Label = ShortNumberText::Format(Bar.Money);
		}
		Page.Today = SignedText::Format(InBinValue);
		Page.Savings = MoneyText::Format(Accounts.Savings);
		Page.Debt = MoneyText::Format(Accounts.Debt);

		const auto Tax = FText::FromString(MoneyText::Format(Accounts.GetTaxSoFar(InDay, InBinValue)));
		const int32 UntilTax = FarmCalendar::DaysPerSeason - DayOfSeason;
		Page.Tax = UntilTax > 0 ? FText::Format(LOCTEXT("Tax", "Tax so far {0}, due in {1} {1}|plural(one=day,other=days)"), Tax, UntilTax)
			: FText::Format(LOCTEXT("TaxTonight", "Tax {0}, due tonight"), Tax);

		for (const auto& Entry : InFarmer.GetFishLog().Entries)
		{
			const auto* Fish = Cast<UItemType>(Entry.Fish.TryLoad());
			if (!Fish) continue;
			Page.Catches.Add({ JournalIcons::Get(FItemKey::OfGoods(Fish)).Picture, Fish->DisplayName,
				FText::Format(LOCTEXT("Catch", "{0} cm, {1} caught"), Entry.BiggestCm, Entry.Count) });
		}

		auto AddTool = [&Page, &InFarmer](EFarmTool InTool, FName InPicture)
		{
			// The first tool is level I.
			Page.Tools.Add({ InPicture, FarmTools::GetToolName(FFarmToolSlot::MakeTool(InTool)),
				FText::FromString(RomanText::Format(InFarmer.GetToolLevel(InTool) + 1)) });
		};
		AddTool(EFarmTool::Hoe, TEXT("Hoe"));
		AddTool(EFarmTool::WateringCan, TEXT("WateringCan"));
		AddTool(EFarmTool::Axe, TEXT("Axe"));
		AddTool(EFarmTool::Pickaxe, TEXT("Pickaxe"));
		return Page;
	}

	FText DescribeWay(const FText& InName, const FIntPoint& InFrom, const FIntPoint& InTo, float InTileSize)
	{
		const auto Way = FVector2f(InTo - InFrom);
		if (Way.IsZero()) return InName;

		constexpr float CmPerMeter = 100.f;
		const int32 Meters = FMath::RoundToInt32(Way.Size() * InTileSize / CmPerMeter);
		// The same yaw as the world's: east 0, growing towards the south.
		const auto Yaw = FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));
		return FText::Format(LOCTEXT("Way", "{0}, {1} {2}"), InName, FText::FromString(DistanceText::Format(Meters)),
			GetDirection(CompassNames::Get(Yaw)));
	}
}

#undef LOCTEXT_NAMESPACE
