// Heatwave water need.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Heatwave.h"

using namespace TileTestUtils;

namespace HeatwaveSpecPrivate
{
	constexpr float NeedTolerance = 0.001f;

	// Float equality within NeedTolerance, printable on failure.
	bool TestNeedEq(FAutomationTestBase& Test, const FString& What, float InActual, float InExpected)
	{
		if (FMath::IsNearlyEqual(InActual, InExpected, NeedTolerance)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), *What, InExpected, InActual));
		return false;
	}
}

using namespace HeatwaveSpecPrivate;

BEGIN_DEFINE_SPEC(FHeatwaveSpec, "ChillFarmGame.Sky.Heatwave", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHeatwaveSpec)

void FHeatwaveSpec::Define()
{
	Describe("IsHeatwave", [this]()
	{
		It("needs a run of at least three hot days", [this]()
		{
			TestEq(*this, TEXT("Two hot days"), Heatwave::IsHeatwave(2), false);
			TestEq(*this, TEXT("Three hot days"), Heatwave::IsHeatwave(3), true);
		});

		It("is never a heatwave without hot days", [this]()
		{
			TestEq(*this, TEXT("Zero hot days"), Heatwave::IsHeatwave(0), false);
			TestEq(*this, TEXT("Negative count"), Heatwave::IsHeatwave(-1), false);
			TestEq(*this, TEXT("Long run"), Heatwave::IsHeatwave(20), true);
		});
	});

	Describe("WaterNeed", [this]()
	{
		It("is 1 until the heatwave starts", [this]()
		{
			TestNeedEq(*this, TEXT("No hot days"), Heatwave::WaterNeed(0), 1.f);
			TestNeedEq(*this, TEXT("Two hot days"), Heatwave::WaterNeed(2), 1.f);
		});

		It("grows by a quarter per hot day past the second", [this]()
		{
			TestNeedEq(*this, TEXT("Three hot days"), Heatwave::WaterNeed(3), 1.25f);
			TestNeedEq(*this, TEXT("Five hot days"), Heatwave::WaterNeed(5), 1.75f);
		});

		It("caps at 2", [this]()
		{
			TestNeedEq(*this, TEXT("Six hot days"), Heatwave::WaterNeed(6), 2.f);
			TestNeedEq(*this, TEXT("Twenty hot days"), Heatwave::WaterNeed(20), 2.f);
		});

		It("treats a negative count as zero", [this]()
		{
			TestNeedEq(*this, TEXT("Negative count"), Heatwave::WaterNeed(-1), 1.f);
		});
	});
}

#endif
