// Joins a list of names into one readable sentence.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ListText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FListTextSpec, "ChillFarmGame.UI.ListText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FListTextSpec)

void FListTextSpec::Define()
{
	Describe("Join", [this]()
	{
		It("gives an empty string for no items", [this]()
		{
			TestEq(*this, TEXT("Empty"), ListText::Join(TArray<FString>()), FString());
		});

		It("gives the item alone for one item", [this]()
		{
			TestEq(*this, TEXT("One"), ListText::Join({ TEXT("a") }), FString(TEXT("a")));
		});

		It("joins two items with 'and'", [this]()
		{
			TestEq(*this, TEXT("Two"), ListText::Join({ TEXT("a"), TEXT("b") }), FString(TEXT("a and b")));
		});

		It("joins three items with commas and 'and'", [this]()
		{
			TestEq(*this, TEXT("Three"), ListText::Join({ TEXT("a"), TEXT("b"), TEXT("c") }), FString(TEXT("a, b and c")));
		});

		It("joins four items with commas and 'and'", [this]()
		{
			TestEq(*this, TEXT("Four"), ListText::Join({ TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d") }), FString(TEXT("a, b, c and d")));
		});
	});
}

#endif
