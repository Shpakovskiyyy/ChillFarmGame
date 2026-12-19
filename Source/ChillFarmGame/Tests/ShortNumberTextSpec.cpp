// Short number text for UI.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShortNumberText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FShortNumberTextSpec, "ChillFarmGame.UI.ShortNumberText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShortNumberTextSpec)

void FShortNumberTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("gives the design's examples", [this]()
		{
			TestEq(*this, TEXT("Zero"), ShortNumberText::Format(0), FString(TEXT("0")));
			TestEq(*this, TEXT("999"), ShortNumberText::Format(999), FString(TEXT("999")));
			TestEq(*this, TEXT("1000"), ShortNumberText::Format(1000), FString(TEXT("1k")));
			TestEq(*this, TEXT("1250"), ShortNumberText::Format(1250), FString(TEXT("1.2k")));
			TestEq(*this, TEXT("999999"), ShortNumberText::Format(999999), FString(TEXT("999.9k")));
			TestEq(*this, TEXT("1000000"), ShortNumberText::Format(1000000), FString(TEXT("1M")));
			TestEq(*this, TEXT("2500000"), ShortNumberText::Format(2500000), FString(TEXT("2.5M")));
			TestEq(*this, TEXT("-1500"), ShortNumberText::Format(-1500), FString(TEXT("-1.5k")));
		});

		It("cuts the decimal off, never rounds it", [this]()
		{
			TestEq(*this, TEXT("1999"), ShortNumberText::Format(1999), FString(TEXT("1.9k")));
			TestEq(*this, TEXT("1099"), ShortNumberText::Format(1099), FString(TEXT("1k")));
			TestEq(*this, TEXT("1999999"), ShortNumberText::Format(1999999), FString(TEXT("1.9M")));
		});

		It("puts the minus in front for negatives", [this]()
		{
			TestEq(*this, TEXT("-999"), ShortNumberText::Format(-999), FString(TEXT("-999")));
			TestEq(*this, TEXT("-1000"), ShortNumberText::Format(-1000), FString(TEXT("-1k")));
			TestEq(*this, TEXT("-999999"), ShortNumberText::Format(-999999), FString(TEXT("-999.9k")));
			TestEq(*this, TEXT("-1000000"), ShortNumberText::Format(-1000000), FString(TEXT("-1M")));
			TestEq(*this, TEXT("-2500000"), ShortNumberText::Format(-2500000), FString(TEXT("-2.5M")));
		});
	});
}

#endif
