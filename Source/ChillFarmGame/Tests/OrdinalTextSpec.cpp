// English ordinal words: 1st, 2nd, 3rd, 4th, with 11, 12 and 13 taking th.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "OrdinalText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FOrdinalTextSpec, "ChillFarmGame.UI.OrdinalText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FOrdinalTextSpec)

void FOrdinalTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("gives the usual English word for every listed number", [this]()
		{
			TestEq(*this, TEXT("1"), OrdinalText::Format(1), FString(TEXT("1st")));
			TestEq(*this, TEXT("2"), OrdinalText::Format(2), FString(TEXT("2nd")));
			TestEq(*this, TEXT("3"), OrdinalText::Format(3), FString(TEXT("3rd")));
			TestEq(*this, TEXT("4"), OrdinalText::Format(4), FString(TEXT("4th")));
			TestEq(*this, TEXT("0"), OrdinalText::Format(0), FString(TEXT("0th")));
		});

		It("gives th to the teens", [this]()
		{
			TestEq(*this, TEXT("11"), OrdinalText::Format(11), FString(TEXT("11th")));
			TestEq(*this, TEXT("12"), OrdinalText::Format(12), FString(TEXT("12th")));
			TestEq(*this, TEXT("13"), OrdinalText::Format(13), FString(TEXT("13th")));
		});

		It("follows the last digit once past the teens", [this]()
		{
			TestEq(*this, TEXT("21"), OrdinalText::Format(21), FString(TEXT("21st")));
			TestEq(*this, TEXT("22"), OrdinalText::Format(22), FString(TEXT("22nd")));
			TestEq(*this, TEXT("23"), OrdinalText::Format(23), FString(TEXT("23rd")));
		});

		It("takes th to 111, 112 and 113 however big the number", [this]()
		{
			TestEq(*this, TEXT("101"), OrdinalText::Format(101), FString(TEXT("101st")));
			TestEq(*this, TEXT("111"), OrdinalText::Format(111), FString(TEXT("111th")));
			TestEq(*this, TEXT("112"), OrdinalText::Format(112), FString(TEXT("112th")));
			TestEq(*this, TEXT("113"), OrdinalText::Format(113), FString(TEXT("113th")));
			TestEq(*this, TEXT("1101"), OrdinalText::Format(1101), FString(TEXT("1101st")));
			TestEq(*this, TEXT("1111"), OrdinalText::Format(1111), FString(TEXT("1111th")));
		});
	});
}

#endif
