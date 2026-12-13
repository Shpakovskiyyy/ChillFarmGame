// The moon phase name for one night.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MoonPhaseName.h"

using namespace TileTestUtils;

namespace MoonPhaseNameSpecPrivate
{
	// EMoonPhaseName is plain C++, not reflected, so the utils' enum printer does not apply: map it
	// to a readable string here for the test messages.
	FString DescribePhase(MoonPhaseNames::EMoonPhaseName InPhase)
	{
		using namespace MoonPhaseNames;
		switch (InPhase)
		{
			case EMoonPhaseName::New:            return TEXT("New");
			case EMoonPhaseName::WaxingCrescent: return TEXT("WaxingCrescent");
			case EMoonPhaseName::FirstQuarter:   return TEXT("FirstQuarter");
			case EMoonPhaseName::WaxingGibbous:  return TEXT("WaxingGibbous");
			case EMoonPhaseName::Full:           return TEXT("Full");
			case EMoonPhaseName::WaningGibbous:  return TEXT("WaningGibbous");
			case EMoonPhaseName::LastQuarter:    return TEXT("LastQuarter");
			case EMoonPhaseName::WaningCrescent: return TEXT("WaningCrescent");
			default:                              return TEXT("Invalid");
		}
	}

	FString DescribePhase01(float InPhase)
	{
		return DescribePhase(MoonPhaseNames::Get(InPhase));
	}
}

using namespace MoonPhaseNameSpecPrivate;

BEGIN_DEFINE_SPEC(FMoonPhaseNameSpec, "ChillFarmGame.Sky.MoonPhaseName", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMoonPhaseNameSpec)

void FMoonPhaseNameSpec::Define()
{
	Describe("Get", [this]()
	{
		It("names the eight phases at their exact points", [this]()
		{
			TestEq(*this, TEXT("0"), DescribePhase01(0.f), FString(TEXT("New")));
			TestEq(*this, TEXT("0.25"), DescribePhase01(0.25f), FString(TEXT("FirstQuarter")));
			TestEq(*this, TEXT("0.5"), DescribePhase01(0.5f), FString(TEXT("Full")));
			TestEq(*this, TEXT("0.75"), DescribePhase01(0.75f), FString(TEXT("LastQuarter")));
		});

		It("holds the given phase names", [this]()
		{
			TestEq(*this, TEXT("0.06"), DescribePhase01(0.06f), FString(TEXT("New")));
			TestEq(*this, TEXT("0.07"), DescribePhase01(0.07f), FString(TEXT("WaxingCrescent")));
			TestEq(*this, TEXT("0.95"), DescribePhase01(0.95f), FString(TEXT("New")));
		});

		It("wraps phases outside 0..1 onto the cycle", [this]()
		{
			TestEq(*this, TEXT("1.25"), DescribePhase01(1.25f), FString(TEXT("FirstQuarter")));
			TestEq(*this, TEXT("-0.25"), DescribePhase01(-0.25f), FString(TEXT("LastQuarter")));
			TestEq(*this, TEXT("2.5"), DescribePhase01(2.5f), FString(TEXT("Full")));
			TestEq(*this, TEXT("-0.5"), DescribePhase01(-0.5f), FString(TEXT("Full")));
			TestEq(*this, TEXT("8"), DescribePhase01(8.f), FString(TEXT("New")));
		});

		It("gives the same answer twice", [this]()
		{
			TestEq(*this, TEXT("Same input"), DescribePhase01(0.33f), DescribePhase01(0.33f));
		});
	});
}

#endif
