// How much firefly activity there is at a given hour and season.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Fireflies.h"

using namespace TileTestUtils;

namespace FirefliesSpecPrivate
{
	// Float amounts are compared with a tolerance, so TileTestUtils has no ToTestString for float.
	constexpr float AmountTolerance = 0.001f;

	void CheckAmount(FAutomationTestBase& Test, const TCHAR* What, float InActual, float InExpected)
	{
		if (FMath::Abs(InActual - InExpected) <= AmountTolerance) return;
		Test.AddError(FString::Printf(TEXT("%s: Expected %.3f, got %.3f"), What, InExpected, InActual));
	}
}

using namespace FirefliesSpecPrivate;

BEGIN_DEFINE_SPEC(FFirefliesSpec, "ChillFarmGame.Sky.Fireflies", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFirefliesSpec)

void FFirefliesSpec::Define()
{
	Describe("Amount", [this]()
	{
		It("rises in summer from 19:00 to 20:00 and stays full until 23:00", [this]()
		{
			CheckAmount(*this, TEXT("19:00"), Fireflies::Amount(19.f, EFarmSeason::Summer), 0.f);
			CheckAmount(*this, TEXT("19:30"), Fireflies::Amount(19.5f, EFarmSeason::Summer), 0.5f);
			CheckAmount(*this, TEXT("20:00"), Fireflies::Amount(20.f, EFarmSeason::Summer), 1.f);
			CheckAmount(*this, TEXT("22:54"), Fireflies::Amount(22.9f, EFarmSeason::Summer), 1.f);
		});

		It("is 0 from 23:00 and before 19:00, including past-midnight hours", [this]()
		{
			CheckAmount(*this, TEXT("23:00"), Fireflies::Amount(23.f, EFarmSeason::Summer), 0.f);
			CheckAmount(*this, TEXT("18:59"), Fireflies::Amount(18.9f, EFarmSeason::Summer), 0.f);
			CheckAmount(*this, TEXT("12:00"), Fireflies::Amount(12.f, EFarmSeason::Summer), 0.f);
			CheckAmount(*this, TEXT("25:00 (1:00 next morning)"), Fireflies::Amount(25.f, EFarmSeason::Summer), 0.f);
		});

		It("is 0 in every season but summer", [this]()
		{
			CheckAmount(*this, TEXT("21:00 Spring"), Fireflies::Amount(21.f, EFarmSeason::Spring), 0.f);
			CheckAmount(*this, TEXT("21:00 Autumn"), Fireflies::Amount(21.f, EFarmSeason::Autumn), 0.f);
			CheckAmount(*this, TEXT("21:00 Winter"), Fireflies::Amount(21.f, EFarmSeason::Winter), 0.f);
		});
	});
}

#endif
