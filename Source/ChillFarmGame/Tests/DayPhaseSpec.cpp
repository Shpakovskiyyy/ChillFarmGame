// The name of the day phase for a clock hour.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DayPhase.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FDayPhaseSpec, "ChillFarmGame.Farming.DayPhase", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDayPhaseSpec)

void FDayPhaseSpec::Define()
{
	Describe("Name", [this]()
	{
		It("names Morning from 5 up to 12", [this]()
		{
			TestEq(*this, TEXT("5"), DayPhase::Name(5.f), FString(TEXT("Morning")));
			TestEq(*this, TEXT("4.99"), DayPhase::Name(4.99f), FString(TEXT("Night")));
			TestEq(*this, TEXT("11.99"), DayPhase::Name(11.99f), FString(TEXT("Morning")));
			TestEq(*this, TEXT("12"), DayPhase::Name(12.f), FString(TEXT("Afternoon")));
		});

		It("names Afternoon from 12 up to 17", [this]()
		{
			TestEq(*this, TEXT("12"), DayPhase::Name(12.f), FString(TEXT("Afternoon")));
			TestEq(*this, TEXT("17"), DayPhase::Name(17.f), FString(TEXT("Evening")));
		});

		It("names Evening from 17 up to 21", [this]()
		{
			TestEq(*this, TEXT("17"), DayPhase::Name(17.f), FString(TEXT("Evening")));
			TestEq(*this, TEXT("21"), DayPhase::Name(21.f), FString(TEXT("Night")));
		});

		It("names everything else Night", [this]()
		{
			TestEq(*this, TEXT("0"), DayPhase::Name(0.f), FString(TEXT("Night")));
			TestEq(*this, TEXT("21.5"), DayPhase::Name(21.5f), FString(TEXT("Night")));
			TestEq(*this, TEXT("23.99"), DayPhase::Name(23.99f), FString(TEXT("Night")));
		});

		It("wraps the hour around 24, also for negative hours", [this]()
		{
			TestEq(*this, TEXT("26 wraps to 2"), DayPhase::Name(26.f), FString(TEXT("Night")));
			TestEq(*this, TEXT("29.5 wraps to 5.5"), DayPhase::Name(29.5f), FString(TEXT("Morning")));
			TestEq(*this, TEXT("-1 wraps to 23"), DayPhase::Name(-1.f), FString(TEXT("Night")));
			TestEq(*this, TEXT("-2 wraps to 22"), DayPhase::Name(-2.f), FString(TEXT("Night")));
			TestEq(*this, TEXT("-18 wraps to 6"), DayPhase::Name(-18.f), FString(TEXT("Morning")));
			TestEq(*this, TEXT("48 wraps to 0"), DayPhase::Name(48.f), FString(TEXT("Night")));
		});
	});
}

#endif
