// Weight text: grams under a kilogram, kilograms with one decimal from 1000 on.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "WeightText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FWeightTextSpec, "ChillFarmGame.UI.WeightText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWeightTextSpec)

void FWeightTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("reads 0 or less as 0 g", [this]()
		{
			TestEq(*this, TEXT("Negative"), WeightText::Format(-1), FString(TEXT("0 g")));
			TestEq(*this, TEXT("Zero"), WeightText::Format(0), FString(TEXT("0 g")));
		});

		It("shows grams below 1000", [this]()
		{
			TestEq(*this, TEXT("One gram"), WeightText::Format(1), FString(TEXT("1 g")));
			TestEq(*this, TEXT("850 grams"), WeightText::Format(850), FString(TEXT("850 g")));
			TestEq(*this, TEXT("999 grams"), WeightText::Format(999), FString(TEXT("999 g")));
		});

		It("switches to kilograms at 1000, rounded down", [this]()
		{
			TestEq(*this, TEXT("1000 grams"), WeightText::Format(1000), FString(TEXT("1.0 kg")));
			TestEq(*this, TEXT("1299 grams"), WeightText::Format(1299), FString(TEXT("1.2 kg")));
			TestEq(*this, TEXT("25000 grams"), WeightText::Format(25000), FString(TEXT("25.0 kg")));
			TestEq(*this, TEXT("100000 grams"), WeightText::Format(100000), FString(TEXT("100.0 kg")));
		});
	});
}

#endif
