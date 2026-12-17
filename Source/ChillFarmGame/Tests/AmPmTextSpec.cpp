// Twelve hour clock text.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "AmPmText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FAmPmTextSpec, "ChillFarmGame.UI.AmPmText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAmPmTextSpec)

void FAmPmTextSpec::Define()
{
	It("writes midnight, noon and the wrap-around points", [this]()
	{
		TestEq(*this, TEXT("Midnight"), AmPmText::Format(0, 5), FString(TEXT("12:05 AM")));
		TestEq(*this, TEXT("End of the day wraps to midnight"), AmPmText::Format(24, 0), FString(TEXT("12:00 AM")));
		TestEq(*this, TEXT("Noon"), AmPmText::Format(12, 0), FString(TEXT("12:00 PM")));
		TestEq(*this, TEXT("One past noon"), AmPmText::Format(13, 30), FString(TEXT("1:30 PM")));
		TestEq(*this, TEXT("Last minute of the day"), AmPmText::Format(23, 59), FString(TEXT("11:59 PM")));
	});

	It("has no leading zero on the hour and pads the minutes", [this]()
	{
		TestEq(*this, TEXT("Single digit hour"), AmPmText::Format(9, 7), FString(TEXT("9:07 AM")));
	});

	It("clamps minutes above 59", [this]()
	{
		TestEq(*this, TEXT("75 minutes reads as 59"), AmPmText::Format(10, 75), FString(TEXT("10:59 AM")));
	});
}

#endif
