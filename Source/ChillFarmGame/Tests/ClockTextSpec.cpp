// How the game clock reads: a fractional hour becomes H:MM text.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ClockText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FClockTextSpec, "ChillFarmGame.UI.ClockText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FClockTextSpec)

void FClockTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("writes H:MM on a 24 hour clock", [this]()
		{
			TestEq(*this, TEXT("6"), ClockText::Format(6.f), FString(TEXT("6:00")));
			TestEq(*this, TEXT("half past"), ClockText::Format(13.5f), FString(TEXT("13:30")));
			TestEq(*this, TEXT("ten past"), ClockText::Format(6.25f), FString(TEXT("6:10")));
			TestEq(*this, TEXT("floored to the step"), ClockText::Format(6.99f), FString(TEXT("6:50")));
		});

		It("wraps hours modulo 24", [this]()
		{
			TestEq(*this, TEXT("midnight"), ClockText::Format(24.f), FString(TEXT("0:00")));
			TestEq(*this, TEXT("past midnight"), ClockText::Format(26.f), FString(TEXT("2:00")));
		});

		It("counts a negative hour as 0", [this]()
		{
			TestEq(*this, TEXT("negative"), ClockText::Format(-1.f), FString(TEXT("0:00")));
			TestEq(*this, TEXT("very negative"), ClockText::Format(-26.5f), FString(TEXT("0:00")));
		});
	});
}

#endif
