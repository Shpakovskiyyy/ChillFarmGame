// How far the current season is toward the next one.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SeasonBlend.h"

using namespace TileTestUtils;

namespace SeasonBlendSpecPrivate
{
	constexpr float BlendTolerance = 0.001f;

	// Float equality with a tolerance: TestEq's operator== is too strict for a blend value.
	void TestAlphaEq(FAutomationTestBase& Test, const FString& What, float InActual, float InExpected)
	{
		if (FMath::Abs(InActual - InExpected) <= BlendTolerance) return;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), *What, InExpected, InActual));
	}
}

using namespace SeasonBlendSpecPrivate;

BEGIN_DEFINE_SPEC(FSeasonBlendSpec, "ChillFarmGame.Sky.SeasonBlend", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSeasonBlendSpec)

void FSeasonBlendSpec::Define()
{
	Describe("Alpha", [this]()
	{
		It("is 0 before the blend and rises on the last four days", [this]()
		{
			TestAlphaEq(*this, TEXT("Day 0"), SeasonBlend::Alpha(0), 0.f);
			TestAlphaEq(*this, TEXT("Day 1"), SeasonBlend::Alpha(1), 0.f);
			TestAlphaEq(*this, TEXT("Day 24"), SeasonBlend::Alpha(24), 0.f);
			TestAlphaEq(*this, TEXT("Day 25"), SeasonBlend::Alpha(25), 0.25f);
			TestAlphaEq(*this, TEXT("Day 26"), SeasonBlend::Alpha(26), 0.5f);
			TestAlphaEq(*this, TEXT("Day 27"), SeasonBlend::Alpha(27), 0.75f);
			TestAlphaEq(*this, TEXT("Day 28"), SeasonBlend::Alpha(28), 1.f);
			TestAlphaEq(*this, TEXT("Day 29"), SeasonBlend::Alpha(29), 0.f);
		});

		It("is 0 for negative and out-of-season days", [this]()
		{
			TestAlphaEq(*this, TEXT("Day -1"), SeasonBlend::Alpha(-1), 0.f);
			TestAlphaEq(*this, TEXT("Day -30"), SeasonBlend::Alpha(-30), 0.f);
			TestAlphaEq(*this, TEXT("Day 56"), SeasonBlend::Alpha(56), 0.f);
		});
	});
}

#endif
