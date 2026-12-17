// Short text for showing a distance.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "DistanceText.h"
#include "TileTestUtils.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FDistanceTextSpec, "ChillFarmGame.UI.DistanceText", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDistanceTextSpec)

void FDistanceTextSpec::Define()
{
	It("reads 0 or less as 0 m", [this]()
	{
		TestEq(*this, TEXT("Negative"), DistanceText::Format(-5), FString(TEXT("0 m")));
		TestEq(*this, TEXT("Zero"), DistanceText::Format(0), FString(TEXT("0 m")));
	});

	It("shows meters below 1000", [this]()
	{
		TestEq(*this, TEXT("85"), DistanceText::Format(85), FString(TEXT("85 m")));
		TestEq(*this, TEXT("999"), DistanceText::Format(999), FString(TEXT("999 m")));
	});

	It("shows kilometers with one decimal, rounded down", [this]()
	{
		TestEq(*this, TEXT("1000"), DistanceText::Format(1000), FString(TEXT("1.0 km")));
		TestEq(*this, TEXT("1500"), DistanceText::Format(1500), FString(TEXT("1.5 km")));
		TestEq(*this, TEXT("1999 rounds down"), DistanceText::Format(1999), FString(TEXT("1.9 km")));
		TestEq(*this, TEXT("Big"), DistanceText::Format(123456), FString(TEXT("123.4 km")));
	});
}

#endif
