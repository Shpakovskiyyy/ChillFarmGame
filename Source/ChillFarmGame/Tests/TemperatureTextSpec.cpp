// How a temperature is written as text.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TemperatureText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FTemperatureTextSpec, "ChillFarmGame.UI.TemperatureText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTemperatureTextSpec)

void FTemperatureTextSpec::Define()
{
	It("rounds to the nearest degree", [this]()
	{
		TestEq(*this, TEXT("12.4"), TemperatureText::Format(12.4f), FString(TEXT("12 \u00B0C")));
		TestEq(*this, TEXT("12.6"), TemperatureText::Format(12.6f), FString(TEXT("13 \u00B0C")));
	});

	It("keeps the minus sign only for a real negative", [this]()
	{
		TestEq(*this, TEXT("-5.2"), TemperatureText::Format(-5.2f), FString(TEXT("-5 \u00B0C")));
		TestEq(*this, TEXT("-0.4"), TemperatureText::Format(-0.4f), FString(TEXT("0 \u00B0C")));
	});

	It("writes whole numbers as they are", [this]()
	{
		TestEq(*this, TEXT("0"), TemperatureText::Format(0.f), FString(TEXT("0 \u00B0C")));
		TestEq(*this, TEXT("31"), TemperatureText::Format(31.f), FString(TEXT("31 \u00B0C")));
	});
}

#endif
