// How strong the morning dew is at a given hour.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Dew.h"

using namespace TileTestUtils;

namespace DewSpecPrivate
{
	constexpr float DewTolerance = 0.001f;

	// Float equality within DewTolerance, printable on failure.
	bool TestFloatEq(FAutomationTestBase& Test, const FString& What, float InActual, float InExpected)
	{
		if (FMath::IsNearlyEqual(InActual, InExpected, DewTolerance)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), *What, InExpected, InActual));
		return false;
	}
}

using namespace DewSpecPrivate;

BEGIN_DEFINE_SPEC(FDewSpec, "ChillFarmGame.Sky.Dew", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDewSpec)

void FDewSpec::Define()
{
	Describe("Strength", [this]()
	{
		It("is full strength from 5:00 to 8:00", [this]()
		{
			TestFloatEq(*this, TEXT("5:00, dry"), Dew::Strength(5.f, false), 0.6f);
			TestFloatEq(*this, TEXT("6:00, rained"), Dew::Strength(6.f, true), 1.0f);
			TestFloatEq(*this, TEXT("7:30, dry"), Dew::Strength(7.5f, false), 0.6f);
			TestFloatEq(*this, TEXT("8:00, dry"), Dew::Strength(8.f, false), 0.6f);
			TestFloatEq(*this, TEXT("8:00, rained"), Dew::Strength(8.f, true), 1.0f);
		});

		It("is 0 before 5:00", [this]()
		{
			TestFloatEq(*this, TEXT("4:59, dry"), Dew::Strength(4.9f, false), 0.f);
			TestFloatEq(*this, TEXT("4:59, rained"), Dew::Strength(4.9f, true), 0.f);
			TestFloatEq(*this, TEXT("0:00, dry"), Dew::Strength(0.f, false), 0.f);
		});

		It("fades in a straight line to 0 at 9:00", [this]()
		{
			TestFloatEq(*this, TEXT("8:30, dry"), Dew::Strength(8.5f, false), 0.3f);
			TestFloatEq(*this, TEXT("8:30, rained"), Dew::Strength(8.5f, true), 0.5f);
			TestFloatEq(*this, TEXT("8:59, dry"), Dew::Strength(8.99f, false), 0.006f);
			TestFloatEq(*this, TEXT("9:00, rained"), Dew::Strength(9.f, true), 0.f);
			TestFloatEq(*this, TEXT("12:00, dry"), Dew::Strength(12.f, false), 0.f);
		});
	});
}

#endif
