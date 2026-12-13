// How slow the farmer walks in snow.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SnowWalking.h"

using namespace TileTestUtils;

namespace SnowWalkingSpecPrivate
{
	// TestEq has no float overload in TileTestUtils, so floats are compared with a tolerance.
	bool NearlyEq(float InA, float InB)
	{
		return FMath::IsNearlyEqual(InA, InB, KINDA_SMALL_NUMBER);
	}
}

using namespace SnowWalkingSpecPrivate;

BEGIN_DEFINE_SPEC(FSnowWalkingSpec, "ChillFarmGame.Sky.SnowWalking", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSnowWalkingSpec)

void FSnowWalkingSpec::Define()
{
	Describe("GetSpeedMultiplier", [this]()
	{
		It("is full speed without snow", [this]()
		{
			TestTrue(TEXT("Cover 0"), NearlyEq(SnowWalking::GetSpeedMultiplier(0.f, false), 1.f));
			TestTrue(TEXT("Cover below 0 clamps to 0"), NearlyEq(SnowWalking::GetSpeedMultiplier(-1.f, false), 1.f));
		});

		It("is full speed on a cleared road", [this]()
		{
			TestTrue(TEXT("Road with deep snow"), NearlyEq(SnowWalking::GetSpeedMultiplier(1.f, true), 1.f));
		});

		It("slows linearly up to DeepCover", [this]()
		{
			TestTrue(TEXT("Cover 0.3"), NearlyEq(SnowWalking::GetSpeedMultiplier(0.3f, false), 0.925f));
			TestTrue(TEXT("Cover DeepCover"), NearlyEq(SnowWalking::GetSpeedMultiplier(SnowWalking::DeepCover, false), SnowWalking::MinSpeedMultiplier));
		});

		It("never slows below MinSpeedMultiplier", [this]()
		{
			TestTrue(TEXT("Cover 1"), NearlyEq(SnowWalking::GetSpeedMultiplier(1.f, false), SnowWalking::MinSpeedMultiplier));
			TestTrue(TEXT("Cover 0.6 equals cover 1"), NearlyEq(SnowWalking::GetSpeedMultiplier(SnowWalking::DeepCover, false), SnowWalking::GetSpeedMultiplier(1.f, false)));
		});
	});
}

#endif
