// Cozy phrasing for how long ago something happened, in whole days.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TimeAgoText.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FTimeAgoTextSpec, "ChillFarmGame.UI.TimeAgoText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTimeAgoTextSpec)

void FTimeAgoTextSpec::Define()
{
	Describe("Format", [this]()
	{
		It("calls 0 and less today", [this]()
		{
			TestEq(*this, TEXT("Negative"), TimeAgoText::Format(-3), FString(TEXT("today")));
			TestEq(*this, TEXT("Zero"), TimeAgoText::Format(0), FString(TEXT("today")));
		});

		It("calls 1 yesterday", [this]()
		{
			TestEq(*this, TEXT("One"), TimeAgoText::Format(1), FString(TEXT("yesterday")));
		});

		It("names days up to a week, weeks up to a month, long ago after", [this]()
		{
			TestEq(*this, TEXT("Six"), TimeAgoText::Format(6), FString(TEXT("6 days ago")));
			TestEq(*this, TEXT("Seven"), TimeAgoText::Format(7), FString(TEXT("1 week ago")));
			TestEq(*this, TEXT("Thirteen"), TimeAgoText::Format(13), FString(TEXT("1 week ago")));
			TestEq(*this, TEXT("Fourteen"), TimeAgoText::Format(14), FString(TEXT("2 weeks ago")));
			TestEq(*this, TEXT("Twenty-seven"), TimeAgoText::Format(27), FString(TEXT("3 weeks ago")));
			TestEq(*this, TEXT("Twenty-eight"), TimeAgoText::Format(28), FString(TEXT("long ago")));
		});
	});
}

#endif
