// What a gem is worth.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "GemValue.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FGemValueSpec, "ChillFarmGame.Resources.GemValue", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FGemValueSpec)

void FGemValueSpec::Define()
{
	Describe("Value", [this]()
	{
		It("pays the worked examples", [this]()
		{
			TestEq(*this, TEXT("No carats is worth nothing"), GemValue::Value(0, 3), 0);
			TestEq(*this, TEXT("1 carat, clarity 0"), GemValue::Value(1, 0), 50);
			TestEq(*this, TEXT("2 carats, clarity 1"), GemValue::Value(2, 1), 200);
			TestEq(*this, TEXT("3 carats, clarity 3"), GemValue::Value(3, 3), 600);
			TestEq(*this, TEXT("Clarity above the maximum counts as the maximum"), GemValue::Value(3, 9), 600);
			TestEq(*this, TEXT("Negative carats count as 0"), GemValue::Value(-1, 2), 0);
		});

		It("grows with clarity up to the maximum", [this]()
		{
			TestEq(*this, TEXT("Clarity 0"), GemValue::Value(2, 0), 100);
			TestEq(*this, TEXT("Clarity 1"), GemValue::Value(2, 1), 200);
			TestEq(*this, TEXT("Clarity 2"), GemValue::Value(2, 2), 300);
			TestEq(*this, TEXT("Clarity 3"), GemValue::Value(2, 3), 400);
			TestEq(*this, TEXT("Clarity 4 still pays as 3"), GemValue::Value(2, 4), 400);
		});

		It("treats negative clarity as 0", [this]()
		{
			TestEq(*this, TEXT("Clarity -1"), GemValue::Value(2, -1), 100);
			TestEq(*this, TEXT("Clarity -5"), GemValue::Value(2, -5), 100);
		});
	});
}

#endif
