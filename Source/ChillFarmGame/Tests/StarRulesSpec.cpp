// Star brightness for the night sky.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "StarRules.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FStarRulesSpec, "ChillFarmGame.Sky.Stars", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStarRulesSpec)

void FStarRulesSpec::Define()
{
	Describe("GetBrightness", [this]()
	{
		It("is dark before and brightest after night falls", [this]()
		{
			TestEqual(TEXT("Before nightfall"), StarRules::GetBrightness(18.f, 0.f, 0.f), 0.f, 1.e-4f);
			TestEqual(TEXT("Night starts"), StarRules::GetBrightness(19.5f, 0.f, 0.f), 0.5f, 1.e-4f);
			TestEqual(TEXT("Full night"), StarRules::GetBrightness(22.f, 0.f, 0.f), 1.f, 1.e-4f);
			TestEqual(TEXT("Cloud above 1 hides every star"), StarRules::GetBrightness(26.f, 2.f, 0.f), 0.f, 1.e-4f);
		});

		It("is dimmed by clouds", [this]()
		{
			TestEqual(TEXT("Half cloud"), StarRules::GetBrightness(22.f, 0.5f, 0.f), 0.5f, 1.e-4f);
			TestEqual(TEXT("Full cloud"), StarRules::GetBrightness(22.f, 1.f, 0.f), 0.f, 1.e-4f);
		});

		It("is washed to half by a full moon", [this]()
		{
			TestEqual(TEXT("Full moon"), StarRules::GetBrightness(22.f, 0.f, 1.f), 0.5f, 1.e-4f);
		});

		It("takes both cloud and moon together", [this]()
		{
			TestEqual(TEXT("Half cloud, half moon"), StarRules::GetBrightness(22.f, 0.5f, 1.f), 0.25f, 1.e-4f);
			TestEqual(TEXT("Moon above 1 counts as a full moon"), StarRules::GetBrightness(22.f, 0.f, 2.f), 0.5f, 1.e-4f);
		});
	});
}

#endif
