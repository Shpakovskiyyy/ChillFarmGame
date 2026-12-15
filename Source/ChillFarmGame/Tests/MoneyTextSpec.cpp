// How a money amount reads on screen: grouped digits, then a space and "g".

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MoneyText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMoneyTextSpec, "ChillFarmGame.UI.MoneyText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMoneyTextSpec)

void FMoneyTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("groups digits in threes with commas", [this]()
		{
			TestEq(*this, TEXT("Zero"), MoneyText::Format(0), FString(TEXT("0 g")));
			TestEq(*this, TEXT("No group"), MoneyText::Format(999), FString(TEXT("999 g")));
			TestEq(*this, TEXT("One group"), MoneyText::Format(1000), FString(TEXT("1,000 g")));
			TestEq(*this, TEXT("Many groups"), MoneyText::Format(1234567), FString(TEXT("1,234,567 g")));
		});

		It("puts the minus sign first", [this]()
		{
			TestEq(*this, TEXT("Negative, grouped"), MoneyText::Format(-1500), FString(TEXT("-1,500 g")));
			TestEq(*this, TEXT("Negative, no group"), MoneyText::Format(-7), FString(TEXT("-7 g")));
		});

		It("does not overflow on the most negative int32", [this]()
		{
			TestEq(*this, TEXT("INT_MIN"), MoneyText::Format(static_cast<int32>(0x80000000)), FString(TEXT("-2,147,483,648 g")));
		});

		It("gives the same text every time", [this]()
		{
			TestEq(*this, TEXT("Twice"), MoneyText::Format(1234567), MoneyText::Format(1234567));
		});
	});
}

#endif
