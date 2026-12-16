// How a duration in minutes is written for the player.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DurationText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FDurationTextSpec, "ChillFarmGame.UI.DurationText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDurationTextSpec)

void FDurationTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("reads zero and negative as \"0 min\"", [this]()
		{
			TestEq(*this, TEXT("0"), DurationText::Format(0), FString(TEXT("0 min")));
			TestEq(*this, TEXT("-10"), DurationText::Format(-10), FString(TEXT("0 min")));
		});

		It("reads under an hour as minutes only", [this]()
		{
			TestEq(*this, TEXT("45"), DurationText::Format(45), FString(TEXT("45 min")));
			TestEq(*this, TEXT("59"), DurationText::Format(59), FString(TEXT("59 min")));
		});

		It("reads whole hours as hours only", [this]()
		{
			TestEq(*this, TEXT("60"), DurationText::Format(60), FString(TEXT("1 h")));
			TestEq(*this, TEXT("1440"), DurationText::Format(1440), FString(TEXT("24 h")));
		});

		It("reads hours and minutes together otherwise", [this]()
		{
			TestEq(*this, TEXT("90"), DurationText::Format(90), FString(TEXT("1 h 30 min")));
			TestEq(*this, TEXT("125"), DurationText::Format(125), FString(TEXT("2 h 5 min")));
		});
	});
}

#endif
