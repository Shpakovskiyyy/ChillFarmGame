// Specs for the farmer's journal (D67): what its pages say, where things are on them, the map and the drawings.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "FarmItems.h"
#include "FarmSaveGame.h"
#include "FishType.h"
#include "ItemType.h"
#include "JournalIcons.h"
#include "JournalLayout.h"
#include "JournalMap.h"
#include "JournalPages.h"
#include "VillageLife.h"
#include "VillagePeople.h"
#include "VillageSchedule.h"
#include "WeatherRules.h"

using namespace TileTestUtils;

namespace JournalSpecPrivate
{
	int32 ToIndex(EJournalPage InPage) { return static_cast<int32>(InPage); }
}

BEGIN_DEFINE_SPEC(FJournalSpec, "ChillFarmGame.UI.Journal", TileTestUtils::SpecFlags)
	void TestPicture(const FItemKey& InItem)
	{
		const auto Icon = JournalIcons::Get(InItem);
		TestTrue(FString::Printf(TEXT("A drawing called %s"), *Icon.Picture.ToString()), JournalIcons::GetAll().Contains(Icon.Picture));
		if (!Icon.Badge.IsNone()) TestTrue(FString::Printf(TEXT("A badge called %s"), *Icon.Badge.ToString()), JournalIcons::GetAll().Contains(Icon.Badge));
	}
END_DEFINE_SPEC(FJournalSpec)

void FJournalSpec::Define()
{
	using namespace JournalSpecPrivate;

	Describe("Drawings", [this]()
	{
		It("exist for everything that can be carried", [this]()
		{
			for (const auto& Item : UCraftBook::Get().Items) TestPicture(FItemKey::OfGoods(Item));
			for (const auto& Crop : UCropBook::Get().Crops)
			{
				for (const auto Kind : { EItemKind::Seed, EItemKind::Produce, EItemKind::Preserves }) TestPicture(FItemKey::OfCrop(Kind, Crop));
			}
			if (const auto* Egg = FarmItems::GetEgg()) TestPicture(FItemKey::OfGoods(Egg));
			for (const auto* Fish : FarmItems::GetFish()) TestPicture(FItemKey::OfGoods(Fish));
		});

		It("exist for every weather and villager", [this]()
		{
			for (const auto Type : { EWeatherType::Clear, EWeatherType::Cloudy, EWeatherType::Rain, EWeatherType::Storm, EWeatherType::Snow })
			{
				TestTrue(TEXT("Weather"), JournalIcons::GetAll().Contains(JournalIcons::GetWeather(Type)));
			}
			for (int32 Villager = 0; Villager < VillageSchedule::TownsfolkCount; ++Villager) TestTrue(TEXT("Work"), JournalIcons::GetAll().Contains(JournalIcons::GetWork(Villager)));
			TestTrue(TEXT("Nobody else"), JournalIcons::GetWork(VillageSchedule::TownsfolkCount).IsNone());
		});

		It("show the crop on a bag of seeds", [this]()
		{
			const UCropType* Crop = UCropBook::Get().Crops[0];
			const auto Icon = JournalIcons::Get(FItemKey::OfCrop(EItemKind::Seed, Crop));
			TestEq(*this, TEXT("Bag"), Icon.Picture, FName(TEXT("Seeds")));
			TestEq(*this, TEXT("Crop"), Icon.Badge, Crop->GetCropId());
		});
	});

	Describe("Pages", [this]()
	{
		It("turn round the ends", [this]()
		{
			TestEq(*this, TEXT("On from the last"), ToIndex(JournalPages::Step(EJournalPage::Map, 1)), ToIndex(EJournalPage::Backpack));
			TestEq(*this, TEXT("Back from the first"), ToIndex(JournalPages::Step(EJournalPage::Backpack, -1)), ToIndex(EJournalPage::Map));
			TestEq(*this, TEXT("In the middle"), ToIndex(JournalPages::Step(EJournalPage::Calendar, 1)), ToIndex(EJournalPage::Village));
		});

		It("list what is carried", [this]()
		{
			const FFarmerTestWorld Test;
			const auto Before = JournalPages::MakeBackpack(*Test.Farmer).Items.Num();
			Test.Farmer->AddItem(EItemKind::Produce, UCropBook::Get().Crops[0], 12);
			const auto Page = JournalPages::MakeBackpack(*Test.Farmer);
			if (!TestEq(*this, TEXT("One more item"), Page.Items.Num(), Before + 1)) return;
			TestEq(*this, TEXT("Count"), Page.Items.Last().Count, FString(TEXT("x12")));
			TestFalse(TEXT("A harvest has a quality"), Page.Items.Last().Quality.IsEmpty());
			TestTrue(TEXT("It can be sold"), Page.Items.Last().Price > 0);
			TestTrue(TEXT("It weighs something"), Page.LoadShare > 0.f && Page.LoadShare <= 1.f);
		});

		It("mark today in the calendar", [this]()
		{
			// The 5th of the second season.
			const auto Page = JournalPages::MakeCalendar(33, 0.5f, nullptr);
			if (!TestEq(*this, TEXT("Days"), Page.Days.Num(), FarmCalendar::DaysPerSeason)) return;
			TestTrue(TEXT("Today"), Page.Days[4].bToday);
			TestTrue(TEXT("Yesterday is past"), Page.Days[3].bPast);
			TestFalse(TEXT("Tomorrow is not"), Page.Days[5].bPast || Page.Days[5].bToday);
			TestEq(*this, TEXT("Moon, festival and birthday"), Page.Notes.Num(), 3);
			TestTrue(TEXT("The moon has a phase"), Page.Notes[0].MoonPhase.IsSet());
		});

		It("tell today's and tomorrow's weather when there is one", [this]()
		{
			FDayWeather Today;
			Today.Type = EWeatherType::Snow;
			const FDayWeather Tomorrow;
			const JournalPages::FCalendarWeather Weather{ Today, Tomorrow, -3 };
			const auto Page = JournalPages::MakeCalendar(90, 0.5f, &Weather);
			if (!TestEq(*this, TEXT("Notes"), Page.Notes.Num(), 5)) return;
			TestEq(*this, TEXT("Today"), Page.Notes[0].Picture, FName(TEXT("Snow")));
			TestTrue(TEXT("Its temperature"), Page.Notes[0].Line.ToString().Contains(TEXT("-3")));
			TestEq(*this, TEXT("Tomorrow"), Page.Notes[1].Picture, FName(TEXT("Clear")));
		});

		It("show the village", [this]()
		{
			FVillageLife Life;
			Life.Talk(1, 4);
			const auto Page = JournalPages::MakeVillage(Life, 7, 5);
			if (!TestEq(*this, TEXT("Friends"), Page.Friends.Num(), VillageSchedule::VillagerCount)) return;
			TestTrue(TEXT("By name"), Page.Friends[1].Name.EqualTo(VillagePeople::Make(7).People[1].Name));
			TestFalse(TEXT("And by work"), Page.Friends[1].Job.IsEmpty());
			TestFalse(TEXT("Talked to one"), Page.Friends[1].Talked.EqualTo(Page.Friends[0].Talked));
			TestFalse(TEXT("The basket asks for something"), Page.Basket.IsEmpty());
			for (const auto& Wish : Page.Basket) TestFalse(TEXT("Nothing given yet"), Wish.bDone);
			TestTrue(TEXT("Orders"), Page.Orders.Num() <= VillageLife::MaxOrders);
		});

		It("list everybody of a town, a few at a time", [this]()
		{
			FVillageLife Life;
			Life.Residents = VillageSchedule::TownsfolkCount;
			const auto Page = JournalPages::MakeVillage(Life, 7, 5);
			TestEq(*this, TEXT("Friends"), Page.Friends.Num(), VillageSchedule::TownsfolkCount);
			for (const auto& Friend : Page.Friends) TestFalse(TEXT("Name and work"), Friend.Name.IsEmpty() || Friend.Job.IsEmpty());

			TestEq(*this, TEXT("Not before the first"), JournalLayout::ClampFriend(-3, Page.Friends.Num()), 0);
			TestEq(*this, TEXT("The last page is full"), JournalLayout::ClampFriend(100, Page.Friends.Num()), Page.Friends.Num() - JournalLayout::FriendRows);
			TestEq(*this, TEXT("A village has nothing to scroll"), JournalLayout::ClampFriend(1, VillageSchedule::VillagerCount), 0);
		});

		It("show the week's income, today's from the bin", [this]()
		{
			const FFarmerTestWorld Test;
			const auto Page = JournalPages::MakeFarmBook(*Test.Farmer, 10, 250);
			if (!TestEq(*this, TEXT("Days"), Page.Week.Num(), JournalPages::DaysPerWeek)) return;
			TestTrue(TEXT("The 10th is a Wednesday"), Page.Week[2].bToday);
			TestEq(*this, TEXT("Today"), Page.Week[2].Money, 250);
			TestTrue(TEXT("Days without income have no label"), Page.Week[3].Label.IsEmpty());
			TestTrue(TEXT("Nothing caught"), Page.Catches.IsEmpty());
			if (!TestEq(*this, TEXT("Tools"), Page.Tools.Num(), 4)) return;
			TestEq(*this, TEXT("The first hoe"), Page.Tools[0].Line.ToString(), FString(TEXT("I")));
		});

		It("show a night's income on the day that ended", [this]()
		{
			const FFarmerTestWorld Test;
			FSavedFarmer Saved;
			Saved.Earnings.Add({ 9, 120 });
			Test.Farmer->RestoreFrom(Saved);
			const auto Page = JournalPages::MakeFarmBook(*Test.Farmer, 10, 0);
			if (!TestEq(*this, TEXT("Days"), Page.Week.Num(), JournalPages::DaysPerWeek)) return;
			TestEq(*this, TEXT("Tuesday the 9th"), Page.Week[1].Money, 120);
			TestEq(*this, TEXT("Today"), Page.Week[2].Money, 0);
		});

		It("tell the way on the map", [this]()
		{
			const auto Name = FText::FromString(TEXT("Village"));
			TestEq(*this, TEXT("North is up"), JournalPages::DescribeWay(Name, FIntPoint(5, 20), FIntPoint(5, 10), 100.f).ToString(), FString(TEXT("Village, 10 m north")));
			TestEq(*this, TEXT("East"), JournalPages::DescribeWay(Name, FIntPoint(0, 0), FIntPoint(20, 0), 100.f).ToString(), FString(TEXT("Village, 20 m east")));
			TestEq(*this, TEXT("There already"), JournalPages::DescribeWay(Name, FIntPoint(5, 5), FIntPoint(5, 5), 100.f).ToString(), FString(TEXT("Village")));
		});
	});

	Describe("Layout", [this]()
	{
		It("centres the notebook on any screen", [this]()
		{
			for (const auto& Screen : { FVector2f(1920.f, 1080.f), FVector2f(1280.f, 1024.f), FVector2f(3440.f, 1440.f) })
			{
				const auto Fit = JournalLayout::Fit(Screen);
				TestTrue(TEXT("Middle to middle"), Fit.ToPicture(Screen * 0.5f).Equals(JournalLayout::Notebook.GetCenter(), 0.1f));
				const auto Corner = Fit.ToPicture(FVector2f::ZeroVector);
				TestTrue(TEXT("All of it is seen"), Corner.X <= JournalLayout::Notebook.Min.X && Corner.Y <= JournalLayout::Notebook.Min.Y);
			}
		});

		It("finds the tab and the slot under the mouse", [this]()
		{
			for (int32 Page = 0; Page < JournalPages::NumPages; ++Page) TestEq(*this, TEXT("Tab"), JournalLayout::FindTab(JournalLayout::GetTab(Page).GetCenter()), Page);
			for (int32 Index = 0; Index < JournalLayout::SlotsShown; ++Index) TestEq(*this, TEXT("Slot"), JournalLayout::FindSlot(JournalLayout::GetSlot(Index).GetCenter()), Index);
			TestEq(*this, TEXT("No tab outside"), JournalLayout::FindTab(FVector2f::ZeroVector), static_cast<int32>(INDEX_NONE));
			TestEq(*this, TEXT("No slot outside"), JournalLayout::FindSlot(FVector2f::ZeroVector), static_cast<int32>(INDEX_NONE));
		});

		It("scrolls no further than the last row", [this]()
		{
			TestEq(*this, TEXT("All of it fits"), JournalLayout::ClampRow(5, JournalLayout::SlotsShown), 0);
			TestEq(*this, TEXT("Two rows more"), JournalLayout::ClampRow(5, JournalLayout::SlotsShown + JournalLayout::SlotColumns + 1), 2);
			TestEq(*this, TEXT("Not above the first"), JournalLayout::ClampRow(-1, 100), 0);
		});

		It("moves the selection a step within the items", [this]()
		{
			// One full row and two more items.
			constexpr int32 Items = JournalLayout::SlotColumns + 2;
			TestEq(*this, TEXT("Right"), JournalLayout::MoveSelection(0, FIntPoint(1, 0), Items), 1);
			TestEq(*this, TEXT("Not past the row's end"), JournalLayout::MoveSelection(JournalLayout::SlotColumns - 1, FIntPoint(1, 0), Items), JournalLayout::SlotColumns - 1);
			TestEq(*this, TEXT("Not left of the row"), JournalLayout::MoveSelection(JournalLayout::SlotColumns, FIntPoint(-1, 0), Items), JournalLayout::SlotColumns);
			TestEq(*this, TEXT("Down into a shorter row"), JournalLayout::MoveSelection(JournalLayout::SlotColumns - 1, FIntPoint(0, 1), Items), Items - 1);
			TestEq(*this, TEXT("Not above the first row"), JournalLayout::MoveSelection(1, FIntPoint(0, -1), Items), 1);
			TestEq(*this, TEXT("Empty"), JournalLayout::MoveSelection(3, FIntPoint(1, 0), 0), 0);
		});

		It("scrolls to the selected item", [this]()
		{
			constexpr int32 Items = JournalLayout::SlotsShown + 2 * JournalLayout::SlotColumns;
			TestEq(*this, TEXT("On the page already"), JournalLayout::GetRowShowing(0, 0, Items), 0);
			TestEq(*this, TEXT("Just below it"), JournalLayout::GetRowShowing(JournalLayout::SlotsShown, 0, Items), 1);
			TestEq(*this, TEXT("Above it"), JournalLayout::GetRowShowing(0, 2, Items), 0);
		});

		It("lights the moon from the right side", [this]()
		{
			const auto New = JournalLayout::GetMoonShadow(0.f, 0.f);
			TestTrue(TEXT("New: all dark"), New.Equals(FVector2f(-1.f, 1.f), 0.01f));
			const auto Waxing = JournalLayout::GetMoonShadow(0.25f, 0.f);
			TestTrue(TEXT("Waxing: dark on the left"), Waxing.Equals(FVector2f(-1.f, 0.f), 0.01f));
			const auto Full = JournalLayout::GetMoonShadow(0.5f, 0.f);
			TestTrue(TEXT("Full: no shadow"), FMath::IsNearlyEqual(Full.X, Full.Y, 0.01f));
			const auto Waning = JournalLayout::GetMoonShadow(0.75f, 0.f);
			TestTrue(TEXT("Waning: dark on the right"), Waning.Equals(FVector2f(0.f, 1.f), 0.01f));
		});
	});

	Describe("Map", [this]()
	{
		It("has every place inside, however far apart", [this]()
		{
			const FIntPoint Places[] = { FIntPoint(1010, 1500), FIntPoint(1700, 1020), FIntPoint(1300, 1300) };
			const auto Window = JournalMap::MakeWindow(Places, 2.f, FIntPoint(4000, 4000));
			TestTrue(TEXT("Its shape"), FMath::IsNearlyEqual(Window.Size.X, Window.Size.Y * 2.f, 0.1f));
			for (const auto& Place : Places)
			{
				const auto Share = Window.ToShare(Place);
				TestTrue(TEXT("Away from the edge"), Share.X > 0.1f && Share.X < 0.9f && Share.Y > 0.1f && Share.Y < 0.9f);
			}
			const FIntPoint One[] = { FIntPoint(5, 5) };
			TestTrue(TEXT("Never closer than this"), JournalMap::MakeWindow(One, 2.f, FIntPoint(1024, 1024)).Size.Y >= JournalMap::MinTilesHigh);
		});

		It("stays on the map, and lies in the middle of a small one", [this]()
		{
			const FIntPoint Corner[] = { FIntPoint(5, 5) };
			const auto Big = JournalMap::MakeWindow(Corner, 2.f, FIntPoint(1024, 1024));
			TestTrue(TEXT("From the corner"), Big.Min.Equals(FVector2f::ZeroVector));
			const auto Small = JournalMap::MakeWindow(Corner, 1.f, FIntPoint(32, 32));
			TestTrue(TEXT("In the middle"), FMath::IsNearlyEqual(Small.Min.X + Small.Size.X * 0.5f, 16.f, 0.01f));
		});

		It("paints the ground, inks its edges and leaves the rest bare", [this]()
		{
			const auto Grid = MakeGrid({
				TEXT("GGWW"),
				TEXT("GGWW") });
			// Ten pixels a tile, with one column of tiles west of the map.
			const JournalMap::FWindow Window{ FVector2f(-1.f, 0.f), FVector2f(5.f, 2.f) };
			const FIntPoint Pixels(50, 20);
			const auto Colors = JournalMap::Paint(Grid, Window, Pixels);
			if (!TestEq(*this, TEXT("Pixels"), Colors.Num(), Pixels.X * Pixels.Y)) return;
			auto At = [&](int32 InX, int32 InY) { return Colors[InX + InY * Pixels.X]; };
			TestTrue(TEXT("Nothing beside the map"), At(3, 5).A == 0);
			TestTrue(TEXT("Grass is not water"), At(15, 5) != At(35, 5));
			TestTrue(TEXT("Ink on the shore"), At(29, 5) != At(15, 5) && At(29, 5) != At(35, 5));
		});
	});
}

#endif
