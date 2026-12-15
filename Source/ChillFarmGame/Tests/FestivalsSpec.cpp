// Festival days: which days of the year hold a festival and how far the next one is.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Festivals.h"
#include "FarmCalendar.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFestivalsSpec, "ChillFarmGame.Farming.Festivals", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFestivalsSpec)

void FFestivalsSpec::Define()
{
	Describe("GetName", [this]()
	{
		It("names the festival on its day, empty otherwise", [this]()
		{
			TestEq(*this, TEXT("Spring 13"), Festivals::GetName(13), FString(TEXT("Flower Fair")));
			TestEq(*this, TEXT("Summer 14"), Festivals::GetName(42), FString(TEXT("Lantern Night")));
			TestEq(*this, TEXT("Autumn 16"), Festivals::GetName(72), FString(TEXT("Harvest Fair")));
			TestEq(*this, TEXT("Winter 25"), Festivals::GetName(109), FString(TEXT("Snow Feast")));
			TestEq(*this, TEXT("Empty on other days"), Festivals::GetName(14), FString());
			TestEq(*this, TEXT("Empty on the first day"), Festivals::GetName(1), FString());
			TestEq(*this, TEXT("Empty on the last day"), Festivals::GetName(112), FString());
		});

		It("repeats the year", [this]()
		{
			TestEq(*this, TEXT("Next spring fair"), Festivals::GetName(125), FString(TEXT("Flower Fair")));
			TestEq(*this, TEXT("One year on"), Festivals::GetName(154), FString(TEXT("Lantern Night")));
			TestEq(*this, TEXT("Two years on"), Festivals::GetName(296), FString(TEXT("Harvest Fair")));
		});

		It("treats a day below 1 as day 1", [this]()
		{
			// Day 1 is the first day of spring, which holds no festival, so these are empty.
			TestEq(*this, TEXT("Day 0"), Festivals::GetName(0), FString());
			TestEq(*this, TEXT("Day -5"), Festivals::GetName(-5), FString());
			TestEq(*this, TEXT("Below 1 is the same day as 1"), Festivals::GetName(0), Festivals::GetName(1));
		});
	});

	Describe("GetDaysUntilNext", [this]()
	{
		It("is 0 on a festival day", [this]()
		{
			TestEq(*this, TEXT("Spring 13"), Festivals::GetDaysUntilNext(13), 0);
			TestEq(*this, TEXT("Summer 14"), Festivals::GetDaysUntilNext(42), 0);
			TestEq(*this, TEXT("Autumn 16"), Festivals::GetDaysUntilNext(72), 0);
			TestEq(*this, TEXT("Winter 25"), Festivals::GetDaysUntilNext(109), 0);
		});

		It("counts the days to the next festival", [this]()
		{
			TestEq(*this, TEXT("Day 1"), Festivals::GetDaysUntilNext(1), 12);
			TestEq(*this, TEXT("Day 14"), Festivals::GetDaysUntilNext(14), 28);
			TestEq(*this, TEXT("Day 110"), Festivals::GetDaysUntilNext(110), 15);
		});

		It("wraps through the year", [this]()
		{
			TestEq(*this, TEXT("Last day of winter"), Festivals::GetDaysUntilNext(112), 13);
			TestEq(*this, TEXT("First day of spring again"), Festivals::GetDaysUntilNext(113), 12);
			TestEq(*this, TEXT("Full years later"), Festivals::GetDaysUntilNext(225), 12);
		});

		It("counts a day below 1 as day 1", [this]()
		{
			TestEq(*this, TEXT("Day 0"), Festivals::GetDaysUntilNext(0), 12);
			TestEq(*this, TEXT("Day -3"), Festivals::GetDaysUntilNext(-3), 12);
		});
	});
}

#endif
