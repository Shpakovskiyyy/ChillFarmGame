// Signed change text for UI: positives get a plus sign, negatives keep their minus, zero is "0".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SignedText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSignedTextSpec, "ChillFarmGame.UI.SignedText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSignedTextSpec)

void FSignedTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("adds a plus sign to positives", [this]()
		{
			TestEq(*this, TEXT("Small positive"), SignedText::Format(5), FString::Printf(TEXT("+5")));
			TestEq(*this, TEXT("Large positive"), SignedText::Format(1200), FString::Printf(TEXT("+1200")));
		});

		It("keeps the minus on negatives", [this]()
		{
			TestEq(*this, TEXT("Negative"), SignedText::Format(-3), FString::Printf(TEXT("-3")));
		});

		It("prints zero without a sign", [this]()
		{
			TestEq(*this, TEXT("Zero"), SignedText::Format(0), FString::Printf(TEXT("0")));
		});

		It("uses no thousands separators", [this]()
		{
			TestEq(*this, TEXT("Four digits"), SignedText::Format(1200), FString::Printf(TEXT("+1200")));
		});
	});
}

#endif
