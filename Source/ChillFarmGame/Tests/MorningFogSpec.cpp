// How thick the morning fog is: clock hour, yesterday's rain and the season.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MorningFog.h"

using namespace TileTestUtils;

namespace MorningFogSpecPrivate
{
	// Floats are compared with a 0.001 tolerance; TestEq's == would be too exact.
	bool MorningFogTestNear(FAutomationTestBase& Test, const TCHAR* What, float Actual, float Expected)
	{
		if (FMath::IsNearlyEqual(Actual, Expected, 0.001f)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %.3f, got %.3f"), What, Expected, Actual));
		return false;
	}
}

using namespace MorningFogSpecPrivate;

BEGIN_DEFINE_SPEC(FMorningFogSpec, "ChillFarmGame.Sky.MorningFog", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMorningFogSpec)

void FMorningFogSpec::Define()
{
	Describe("GetStrength", [this]()
	{
		It("is at full peak before 7:00", [this]()
		{
			MorningFogTestNear(*this, TEXT("Spring, no rain"), MorningFog::GetStrength(6.f, false, EFarmSeason::Spring), 0.5f);
			MorningFogTestNear(*this, TEXT("Summer, rain"), MorningFog::GetStrength(6.f, true, EFarmSeason::Summer), 0.5f);
			MorningFogTestNear(*this, TEXT("Autumn, rain"), MorningFog::GetStrength(7.f, true, EFarmSeason::Autumn), 1.0f);
			MorningFogTestNear(*this, TEXT("Winter, rain at 7:00"), MorningFog::GetStrength(7.f, true, EFarmSeason::Winter), 0.8f);
		});

		It("fades in a straight line between 7:00 and 10:00", [this]()
		{
			MorningFogTestNear(*this, TEXT("Spring, no rain at 8.5"), MorningFog::GetStrength(8.5f, false, EFarmSeason::Spring), 0.25f);
			MorningFogTestNear(*this, TEXT("Winter, rain at 8.5"), MorningFog::GetStrength(8.5f, true, EFarmSeason::Winter), 0.4f);
		});

		It("is 0 from 10:00 on", [this]()
		{
			MorningFogTestNear(*this, TEXT("Autumn, rain at 10:00"), MorningFog::GetStrength(10.f, true, EFarmSeason::Autumn), 0.f);
			MorningFogTestNear(*this, TEXT("Winter, rain at noon"), MorningFog::GetStrength(12.f, true, EFarmSeason::Winter), 0.f);
		});

		It("is thinner in summer than in spring", [this]()
		{
			MorningFogTestNear(*this, TEXT("Summer, no rain"), MorningFog::GetStrength(6.f, false, EFarmSeason::Summer), 0.2f);
		});

		It("stays within 0..1", [this]()
		{
			for (float Hour = 0.f; Hour <= 26.f; Hour += 0.25f)
			{
				for (const EFarmSeason Season : { EFarmSeason::Spring, EFarmSeason::Summer, EFarmSeason::Autumn, EFarmSeason::Winter })
				{
					for (const bool bRained : { false, true })
					{
						const float Strength = MorningFog::GetStrength(Hour, bRained, Season);
						TestTrue(FString::Printf(TEXT("hour %.2f in range"), Hour), Strength >= 0.f && Strength <= 1.f);
					}
				}
			}
		});
	});
}

#endif
