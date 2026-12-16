// Pure rules for blending between the three-quarter view and the low view behind the farmer.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShoulderCamera.h"

using namespace TileTestUtils;

namespace ShoulderCameraSpecPrivate
{
	// TileTestUtils has no readable printer for floats, so floats get their own check.
	bool TestEqFloat(FAutomationTestBase& Test, const TCHAR* What, float Actual, float Expected)
	{
		if (FMath::IsNearlyEqual(Actual, Expected, 1e-4f)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), What, Expected, Actual));
		return false;
	}

	const FShoulderCameraPose FarPose{ 2000.f, -55.f, 0.f };
	const FShoulderCameraPose NearPose{ 300.f, -10.f, 60.f, 40.f, 75.f, 1.f };
}

using namespace ShoulderCameraSpecPrivate;

BEGIN_DEFINE_SPEC(FShoulderCameraSpec, "ChillFarmGame.Player.ShoulderCamera", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShoulderCameraSpec)

void FShoulderCameraSpec::Define()
{
	Describe("StepBlend", [this]()
	{
		It("moves alpha towards 1 when the shoulder is asked for", [this]()
		{
			TestEqFloat(*this, TEXT("from 0 with 0.2 s"), ShoulderCamera::StepBlend(0.f, true, 0.2f), 0.5f);
			TestEqFloat(*this, TEXT("already half with 1 s"), ShoulderCamera::StepBlend(0.5f, true, 1.f), 1.f);
		});

		It("moves alpha towards 0 when the shoulder is let go", [this]()
		{
			TestEqFloat(*this, TEXT("from 1 with 0.1 s"), ShoulderCamera::StepBlend(1.f, false, 0.1f), 0.75f);
			TestEqFloat(*this, TEXT("from 0.5 with 0.1 s"), ShoulderCamera::StepBlend(0.5f, false, 0.1f), 0.25f);
		});

		It("does not run backwards on a negative delta", [this]()
		{
			TestEqFloat(*this, TEXT("negative delta"), ShoulderCamera::StepBlend(0.5f, true, -1.f), 0.5f);
		});

		It("clamps alpha to 0..1", [this]()
		{
			TestEqFloat(*this, TEXT("overshoot stays at 1"), ShoulderCamera::StepBlend(1.f, true, 0.2f), 1.f);
			TestEqFloat(*this, TEXT("undershoot stays at 0"), ShoulderCamera::StepBlend(0.f, false, 0.2f), 0.f);
		});

		It("takes BlendSeconds to cross from 0 to 1", [this]()
		{
			TestEqFloat(*this, TEXT("full blend"), ShoulderCamera::StepBlend(0.f, true, ShoulderCamera::BlendSeconds), 1.f);
		});
	});

	Describe("Blend", [this]()
	{
		It("gives the far pose at alpha 0 and the near pose at alpha 1", [this]()
		{
			const auto AtFar = ShoulderCamera::Blend(FarPose, NearPose, 0.f);
			TestEqFloat(*this, TEXT("alpha 0, arm"), AtFar.ArmLength, 2000.f);
			TestEqFloat(*this, TEXT("alpha 0, pitch"), AtFar.Pitch, -55.f);
			TestEqFloat(*this, TEXT("alpha 0, side"), AtFar.SideOffset, 0.f);

			const auto AtNear = ShoulderCamera::Blend(FarPose, NearPose, 1.f);
			TestEqFloat(*this, TEXT("alpha 1, arm"), AtNear.ArmLength, 300.f);
			TestEqFloat(*this, TEXT("alpha 1, pitch"), AtNear.Pitch, -10.f);
			TestEqFloat(*this, TEXT("alpha 1, side"), AtNear.SideOffset, 60.f);
		});

		It("is halfway between the poses at alpha 0.5", [this]()
		{
			// 3a^2 - 2a^3 leaves 0.5 unchanged, so the mix is a plain midpoint.
			const auto Mid = ShoulderCamera::Blend(FarPose, NearPose, 0.5f);
			TestEqFloat(*this, TEXT("alpha 0.5, arm"), Mid.ArmLength, 1150.f);
			TestEqFloat(*this, TEXT("alpha 0.5, pitch"), Mid.Pitch, -32.5f);
			TestEqFloat(*this, TEXT("alpha 0.5, side"), Mid.SideOffset, 30.f);
			TestEqFloat(*this, TEXT("alpha 0.5, lift"), Mid.Lift, 20.f);
			TestEqFloat(*this, TEXT("alpha 0.5, lens"), Mid.FieldOfView, 65.f);
			TestEqFloat(*this, TEXT("alpha 0.5, weight"), Mid.ShoulderWeight, 0.5f);
		});

		It("treats an alpha outside 0..1 as the nearest end", [this]()
		{
			const auto Over = ShoulderCamera::Blend(FarPose, NearPose, 2.f);
			TestEqFloat(*this, TEXT("alpha 2, arm"), Over.ArmLength, 300.f);
			const auto Under = ShoulderCamera::Blend(FarPose, NearPose, -1.f);
			TestEqFloat(*this, TEXT("alpha -1, arm"), Under.ArmLength, 2000.f);
		});

		It("holds still in the middle: smoothing never overshoots", [this]()
		{
			for (float A = 0.f; A <= 1.0001f; A += 0.1f)
			{
				const auto Clamped = FMath::Clamp(A, 0.f, 1.f);
				const auto S = Clamped * Clamped * (3.f - 2.f * Clamped);
				const auto Pose = ShoulderCamera::Blend(FarPose, NearPose, Clamped);
				TestEqFloat(*this, TEXT("same smoothstep for weight"), Pose.ShoulderWeight, S);
				TestEqFloat(*this, TEXT("same smoothstep for FOV"), Pose.FieldOfView, 55.f + 20.f * S);
				const auto bArmInRange = FMath::IsWithinInclusive(Pose.ArmLength, 300.f - 1e-3f, 2000.f + 1e-3f);
				const auto bMatchesRule = FMath::IsNearlyEqual(Pose.ArmLength, FMath::Lerp(2000.f, 300.f, S), 1e-3f);
				TestTrue(FString::Printf(TEXT("alpha %f"), A), bArmInRange && bMatchesRule);
			}
		});
	});
}

#endif
