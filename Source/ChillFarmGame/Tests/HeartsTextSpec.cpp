// Friendship hearts text.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "HeartsText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FHeartsTextSpec, "ChillFarmGame.UI.HeartsText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHeartsTextSpec)

void FHeartsTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("reads one heart at the threshold and plural everywhere else", [this]()
		{
			TestEq(*this, TEXT("0 points"), HeartsText::Format(0), FString(TEXT("0 hearts")));
			TestEq(*this, TEXT("249 points"), HeartsText::Format(249), FString(TEXT("0 hearts")));
			TestEq(*this, TEXT("250 points"), HeartsText::Format(250), FString(TEXT("1 heart")));
			TestEq(*this, TEXT("500 points"), HeartsText::Format(500), FString(TEXT("2 hearts")));
			TestEq(*this, TEXT("2500 points"), HeartsText::Format(2500), FString(TEXT("10 hearts")));
			TestEq(*this, TEXT("9999 points"), HeartsText::Format(9999), FString(TEXT("10 hearts")));
			TestEq(*this, TEXT("negative points"), HeartsText::Format(-10), FString(TEXT("0 hearts")));
		});
	});
}

#endif
