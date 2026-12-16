// The "current / max" progress text rule.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ProgressText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FProgressTextSpec, "ChillFarmGame.UI.ProgressText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FProgressTextSpec)

void FProgressTextSpec::Define()
{
	It("shows the current value out of the max", [this]()
	{
		TestEq(*this, TEXT("3 of 10"), ProgressText::Format(3, 10), FString(TEXT("3 / 10")));
		TestEq(*this, TEXT("0 of 10"), ProgressText::Format(0, 10), FString(TEXT("0 / 10")));
	});

	It("clamps the current value to 0..max", [this]()
	{
		TestEq(*this, TEXT("Over max shows max"), ProgressText::Format(15, 10), FString(TEXT("10 / 10")));
		TestEq(*this, TEXT("Below zero shows zero"), ProgressText::Format(-2, 10), FString(TEXT("0 / 10")));
	});

	It("shows 0 / 0 when the max is 0 or less", [this]()
	{
		TestEq(*this, TEXT("Zero max"), ProgressText::Format(5, 0), FString(TEXT("0 / 0")));
		TestEq(*this, TEXT("Negative max"), ProgressText::Format(5, -3), FString(TEXT("0 / 0")));
	});
}

#endif
