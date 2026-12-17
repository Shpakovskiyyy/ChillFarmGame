// Plural text for counts.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PluralText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FPluralTextSpec, "ChillFarmGame.UI.PluralText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPluralTextSpec)

void FPluralTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("keeps the noun for a count of exactly 1", [this]()
		{
			TestEq(*this, TEXT("1 egg keeps noun"), PluralText::Format(1, TEXT("egg")), FString(TEXT("1 egg")));
			TestEq(*this, TEXT("1 glass keeps noun"), PluralText::Format(1, TEXT("glass")), FString(TEXT("1 glass")));
		});

		It("adds s for other counts of a plain noun", [this]()
		{
			TestEq(*this, TEXT("2 egg"), PluralText::Format(2, TEXT("egg")), FString(TEXT("2 eggs")));
			TestEq(*this, TEXT("0 egg"), PluralText::Format(0, TEXT("egg")), FString(TEXT("0 eggs")));
			TestEq(*this, TEXT("-1 egg"), PluralText::Format(-1, TEXT("egg")), FString(TEXT("-1 eggs")));
		});

		It("adds es when the noun ends in s", [this]()
		{
			TestEq(*this, TEXT("2 glass"), PluralText::Format(2, TEXT("glass")), FString(TEXT("2 glasses")));
		});
	});
}

#endif
