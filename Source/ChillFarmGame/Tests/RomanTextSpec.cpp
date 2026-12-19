// Roman numeral text.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "RomanText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FRomanTextSpec, "ChillFarmGame.UI.RomanText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FRomanTextSpec)

void FRomanTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("formats the numbers from 1 to 3999", [this]()
		{
			TestEq(*this, TEXT("1"), RomanText::Format(1), FString(TEXT("I")));
			TestEq(*this, TEXT("4"), RomanText::Format(4), FString(TEXT("IV")));
			TestEq(*this, TEXT("9"), RomanText::Format(9), FString(TEXT("IX")));
			TestEq(*this, TEXT("14"), RomanText::Format(14), FString(TEXT("XIV")));
			TestEq(*this, TEXT("40"), RomanText::Format(40), FString(TEXT("XL")));
			TestEq(*this, TEXT("90"), RomanText::Format(90), FString(TEXT("XC")));
			TestEq(*this, TEXT("400"), RomanText::Format(400), FString(TEXT("CD")));
			TestEq(*this, TEXT("1987"), RomanText::Format(1987), FString(TEXT("MCMLXXXVII")));
			TestEq(*this, TEXT("2026"), RomanText::Format(2026), FString(TEXT("MMXXVI")));
			TestEq(*this, TEXT("3999"), RomanText::Format(3999), FString(TEXT("MMMCMXCIX")));
		});

		It("gives empty text outside 1 to 3999", [this]()
		{
			TestEq(*this, TEXT("0"), RomanText::Format(0), FString());
			TestEq(*this, TEXT("4000"), RomanText::Format(4000), FString());
			TestEq(*this, TEXT("negative"), RomanText::Format(-1), FString());
			TestEq(*this, TEXT("far negative"), RomanText::Format(-3999), FString());
			TestEq(*this, TEXT("far above"), RomanText::Format(100000), FString());
		});
	});
}

#endif
