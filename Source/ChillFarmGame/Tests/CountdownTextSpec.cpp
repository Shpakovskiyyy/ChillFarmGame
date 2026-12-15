// Wording of how far away a day count is.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CountdownText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCountdownTextSpec, "ChillFarmGame.UI.CountdownText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCountdownTextSpec)

void FCountdownTextSpec::Define()
{
	Describe("Make", [this]()
	{
		It("reads past days, today and tomorrow by name", [this]()
		{
			TestEq(*this, TEXT("Yesterday"), CountdownText::Make(-1), FString(TEXT("Past")));
			TestEq(*this, TEXT("Today"), CountdownText::Make(0), FString(TEXT("Today")));
			TestEq(*this, TEXT("Tomorrow"), CountdownText::Make(1), FString(TEXT("Tomorrow")));
		});

		It("reads small counts as days and large counts as whole weeks", [this]()
		{
			TestEq(*this, TEXT("Two days"), CountdownText::Make(2), FString(TEXT("In 2 days")));
			TestEq(*this, TEXT("Thirteen days"), CountdownText::Make(13), FString(TEXT("In 13 days")));
			TestEq(*this, TEXT("Fourteen days"), CountdownText::Make(14), FString(TEXT("In 2 weeks")));
			TestEq(*this, TEXT("Twenty days"), CountdownText::Make(20), FString(TEXT("In 2 weeks")));
			TestEq(*this, TEXT("Twenty-one days"), CountdownText::Make(21), FString(TEXT("In 3 weeks")));
		});

		It("keeps counting weeks past the examples", [this]()
		{
			TestEq(*this, TEXT("Twenty-eight days"), CountdownText::Make(28), FString(TEXT("In 4 weeks")));
			TestEq(*this, TEXT("One hundred days"), CountdownText::Make(100), FString(TEXT("In 14 weeks")));
		});
	});
}

#endif
