// Shadow length through the day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShadowLength.h"

using namespace TileTestUtils;

namespace ShadowLengthSpecPrivate
{
	// Floats need a tolerance, which TileTestUtils::TestEq does not take.
	bool NearlyEq(FAutomationTestBase& Test, const TCHAR* What, float InActual, float InExpected)
	{
		if (FMath::IsNearlyEqual(InActual, InExpected, 0.001f)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %.3f, got %.3f"), What, InExpected, InActual));
		return false;
	}
}

using namespace ShadowLengthSpecPrivate;

BEGIN_DEFINE_SPEC(FShadowLengthSpec, "ChillFarmGame.Sky.ShadowLength", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShadowLengthSpec)

void FShadowLengthSpec::Define()
{
	Describe("Multiplier", [this]()
	{
		It("is shortest at noon", [this]()
		{
			NearlyEq(*this, TEXT("12:00"), ShadowLength::Multiplier(12.f), 0.5f);
		});

		It("is longest at 6:00 and 18:00", [this]()
		{
			NearlyEq(*this, TEXT("6:00"), ShadowLength::Multiplier(6.f), 3.f);
			NearlyEq(*this, TEXT("18:00"), ShadowLength::Multiplier(18.f), 3.f);
		});

		It("matches the examples at 9 and 15", [this]()
		{
			NearlyEq(*this, TEXT("9:00"), ShadowLength::Multiplier(9.f), 1.75f);
			NearlyEq(*this, TEXT("15:00"), ShadowLength::Multiplier(15.f), 1.75f);
		});

		It("is the long 3.0 outside the day", [this]()
		{
			NearlyEq(*this, TEXT("3:00"), ShadowLength::Multiplier(3.f), 3.f);
			NearlyEq(*this, TEXT("22:00"), ShadowLength::Multiplier(22.f), 3.f);
		});

		It("treats an hour outside 0..24 as outside the day", [this]()
		{
			NearlyEq(*this, TEXT("-1:00"), ShadowLength::Multiplier(-1.f), 3.f);
			NearlyEq(*this, TEXT("25:00"), ShadowLength::Multiplier(25.f), 3.f);
		});

		It("stays within 0.5 to 3.0 across the day", [this]()
		{
			float Minimum = TNumericLimits<float>::Max();
			float Maximum = TNumericLimits<float>::Lowest();
			for (float Hour = 0.f; Hour <= 24.f; Hour += 0.25f)
			{
				const float Value = ShadowLength::Multiplier(Hour);
				Minimum = FMath::Min(Minimum, Value);
				Maximum = FMath::Max(Maximum, Value);
			}
			NearlyEq(*this, TEXT("Minimum"), Minimum, 0.5f);
			NearlyEq(*this, TEXT("Maximum"), Maximum, 3.f);
		});
	});
}

#endif
