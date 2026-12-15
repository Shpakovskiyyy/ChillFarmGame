// The text shown for a day number, e.g. "Spring 1, Year 1".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DateText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FDateTextSpec, "ChillFarmGame.UI.DateText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDateTextSpec)

void FDateTextSpec::Define()
{
	It("shows the season and day of season of the day number", [this]()
	{
		TestEq(*this, TEXT("Day 1"), DateText::Format(1), FString(TEXT("Spring 1, Year 1")));
		TestEq(*this, TEXT("Last day of spring"), DateText::Format(28), FString(TEXT("Spring 28, Year 1")));
		TestEq(*this, TEXT("First day of summer"), DateText::Format(29), FString(TEXT("Summer 1, Year 1")));
	});

	It("reaches winter and the next year", [this]()
	{
		TestEq(*this, TEXT("First day of winter"), DateText::Format(85), FString(TEXT("Winter 1, Year 1")));
		TestEq(*this, TEXT("Last day of the year"), DateText::Format(112), FString(TEXT("Winter 28, Year 1")));
		TestEq(*this, TEXT("First day of the second year"), DateText::Format(113), FString(TEXT("Spring 1, Year 2")));
	});

	It("counts a day below 1 as day 1", [this]()
	{
		TestEq(*this, TEXT("Day 0"), DateText::Format(0), FString(TEXT("Spring 1, Year 1")));
		TestEq(*this, TEXT("Day -5"), DateText::Format(-5), FString(TEXT("Spring 1, Year 1")));
	});
}

#endif
