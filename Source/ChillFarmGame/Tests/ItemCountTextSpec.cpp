// Display text for a stack count.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ItemCountText.h"

using namespace TileTestUtils;

namespace ItemCountTextSpecPrivate
{
	// Every count the design names, with its expected text. The boundaries 1, 2, 999, 1000,
	// 9999 and 10000 are all in here.
	const struct FItemCountTextExample
	{
		int32 Count;
		const TCHAR* Expected;
	} Examples[] = {
		{ 1, TEXT("") },
		{ 0, TEXT("") },
		{ -3, TEXT("") },
		{ 2, TEXT("x2") },
		{ 999, TEXT("x999") },
		{ 1000, TEXT("x1.0k") },
		{ 1234, TEXT("x1.2k") },
		{ 9999, TEXT("x9.9k") },
		{ 10000, TEXT("x10k") },
		{ 25999, TEXT("x25k") }
	};
}

BEGIN_DEFINE_SPEC(FItemCountTextSpec, "ChillFarmGame.UI.ItemCountText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FItemCountTextSpec)

void FItemCountTextSpec::Define()
{
	It("gives exactly the designed text for every count", [this]()
	{
		for (const auto& Example : ItemCountTextSpecPrivate::Examples)
		{
			const auto Text = ItemCountText::Format(Example.Count);
			TestEq(*this, FString::Printf(TEXT("Count %d"), Example.Count), Text, FString(Example.Expected));
		}
	});
}

#endif
