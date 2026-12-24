// How bright the farm lamps are at a given hour.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "LampRules.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FLampRulesSpec, "ChillFarmGame.Sky.LampRules", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FLampRulesSpec)

void FLampRulesSpec::Define()
{
	Describe("GetBrightness", [this]()
	{
		It("is full before the dawn fade", [this]()
		{
			TestTrue(TEXT("2 AM"), FMath::IsNearlyEqual(LampRules::GetBrightness(2.f), 1.f));
			TestTrue(TEXT("6 AM"), FMath::IsNearlyEqual(LampRules::GetBrightness(6.f), 1.f));
		});

		It("fades down to 0 at 7", [this]()
		{
			TestTrue(TEXT("Half past 6"), FMath::IsNearlyEqual(LampRules::GetBrightness(6.5f), 0.5f));
			TestTrue(TEXT("7 AM"), FMath::IsNearlyEqual(LampRules::GetBrightness(7.f), 0.f));
		});

		It("follows the dark when that comes first", [this]()
		{
			TestTrue(TEXT("A dark winter afternoon"), FMath::IsNearlyEqual(LampRules::GetBrightness(17.f, 0.8f), 0.8f));
			TestTrue(TEXT("A light summer evening"), FMath::IsNearlyEqual(LampRules::GetBrightness(19.f, 0.f), 1.f));
			TestTrue(TEXT("Noon"), FMath::IsNearlyEqual(LampRules::GetBrightness(12.f, 0.f), 0.f));
		});

		It("is dark through the day", [this]()
		{
			TestTrue(TEXT("Noon"), FMath::IsNearlyEqual(LampRules::GetBrightness(12.f), 0.f));
			TestTrue(TEXT("6 PM"), FMath::IsNearlyEqual(LampRules::GetBrightness(18.f), 0.f));
		});

		It("fades up to full at 19", [this]()
		{
			TestTrue(TEXT("Half past 6 in the evening"), FMath::IsNearlyEqual(LampRules::GetBrightness(18.5f), 0.5f));
			TestTrue(TEXT("7 PM"), FMath::IsNearlyEqual(LampRules::GetBrightness(19.f), 1.f));
			TestTrue(TEXT("2 AM (next day)"), FMath::IsNearlyEqual(LampRules::GetBrightness(26.f), 1.f));
		});
	});
}

#endif
