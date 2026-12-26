// Specs for the camera's maths (CameraRigRules): zoom steps and range, tilt with the
// zoom, frame-rate independent easing and Q/E steps. Pure functions, no world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CameraRigRules.h"

using namespace CameraRigRules;

BEGIN_DEFINE_SPEC(FCameraRigSpec, "ChillFarmGame.Player.CameraRig", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCameraRigSpec)

void FCameraRigSpec::Define()
{
	Describe("Zoom", [this]()
	{
		It("steps by the same factor near and far, inwards for positive notches", [this]()
		{
			const FCameraRigTuning Tuning;
			const auto Start = 2000.f;
			const auto In = StepZoom(Start, 1.f, Tuning);
			TestTrue(TEXT("a positive notch zooms in"), In < Start);
			TestEqual(TEXT("by the step"), Start / In, Tuning.ZoomStep, 1e-3f);
			TestEqual(TEXT("in then out returns"), StepZoom(In, -1.f, Tuning), Start, 1e-2f);
		});

		It("stays within the range however far it is pushed", [this]()
		{
			const FCameraRigTuning Tuning;
			TestEqual(TEXT("all the way in"), StepZoom(2000.f, 100.f, Tuning), Tuning.ShoulderDistance);
			TestEqual(TEXT("all the way out"), StepZoom(2000.f, -100.f, Tuning), Tuning.MaxDistance);
			TestEqual(TEXT("an out-of-range start is pulled in"), StepZoom(99999.f, 0.f, Tuning), Tuning.MaxDistance);
		});

		It("tilts from the near pitch to the far pitch, within the 50 to 60 degree view", [this]()
		{
			const FCameraRigTuning Tuning;
			TestEqual(TEXT("near"), PitchForDistance(Tuning.MinDistance, Tuning), Tuning.NearPitch);
			TestEqual(TEXT("far"), PitchForDistance(Tuning.MaxDistance, Tuning), Tuning.FarPitch);
			const float Start = PitchForDistance(Tuning.StartDistance, Tuning);
			TestTrue(FString::Printf(TEXT("start pitch %.1f is between"), Start), Start > Tuning.NearPitch && Start < Tuning.FarPitch);
			TestTrue(TEXT("defaults stay in the three-quarter range"), Tuning.NearPitch >= 50.f && Tuning.FarPitch <= 60.f);
		});
	});

	Describe("Shoulder zoom", [this]()
	{
		It("keeps the original farming range and joins it continuously at the near end", [this]()
		{
			const FCameraRigTuning Tuning;
			for (int32 Distance = 1000; Distance <= 3600; Distance += 100)
			{
				const auto Pose = PoseForDistance(Distance, Tuning);
				TestEqual(TEXT("arm"), Pose.ArmLength, static_cast<float>(Distance));
				TestEqual(TEXT("pitch"), Pose.Pitch, -50.f - (Distance - 1000) / 260.f, 1e-4f);
				TestEqual(TEXT("field"), Pose.FieldOfView, 55.f);
				TestEqual(TEXT("centred"), Pose.SideOffset, 0.f);
				TestEqual(TEXT("no lift"), Pose.Lift, 0.f);
				TestEqual(TEXT("no blend"), Pose.ShoulderWeight, 0.f);
			}
			const auto Below = PoseForDistance(999.99f, Tuning);
			TestEqual(TEXT("no arm jump"), Below.ArmLength, 1000.f, 0.001f);
			TestEqual(TEXT("no tilt jump"), Below.Pitch, -50.f, 0.001f);
			TestEqual(TEXT("no sideways jump"), Below.SideOffset, 0.f, 0.001f);
			TestEqual(TEXT("no rise"), Below.Lift, 0.f, 0.001f);
			TestEqual(TEXT("no lens jump"), Below.FieldOfView, 55.f, 0.001f);
		});

		It("moves monotonically from the farmer to the far end without a jump", [this]()
		{
			const FCameraRigTuning Tuning;
			auto Last = PoseForDistance(0.f, Tuning);
			TestEqual(TEXT("arm"), Last.ArmLength, 380.f);
			TestEqual(TEXT("pitch"), Last.Pitch, -10.f);
			TestEqual(TEXT("right"), Last.SideOffset, 84.f);
			TestEqual(TEXT("up"), Last.Lift, 50.f);
			TestEqual(TEXT("wide"), Last.FieldOfView, 78.f);
			TestEqual(TEXT("full blend"), Last.ShoulderWeight, 1.f);
			for (int32 Cm = 380; Cm <= 3600; ++Cm)
			{
				const auto Pose = PoseForDistance(Cm, Tuning);
				const auto bSmooth = FMath::IsWithinInclusive(Pose.ArmLength - Last.ArmLength, 0.f, 2.f)
					&& FMath::IsWithinInclusive(Last.Pitch - Pose.Pitch, 0.f, 0.15f)
					&& FMath::IsWithinInclusive(Last.SideOffset - Pose.SideOffset, 0.f, 0.3f)
					&& FMath::IsWithinInclusive(Last.Lift - Pose.Lift, 0.f, 0.2f)
					&& FMath::IsWithinInclusive(Last.FieldOfView - Pose.FieldOfView, 0.f, 0.1f)
					&& FMath::IsWithinInclusive(Last.ShoulderWeight - Pose.ShoulderWeight, 0.f, 0.004f);
				if (!bSmooth)
				{
					AddError(FString::Printf(TEXT("Discontinuity or reversal at %d cm"), Cm));
					break;
				}
				Last = Pose;
			}
		});

		It("reverses on the same path over several notches with saved farming settings", [this]()
		{
			FCameraRigTuning Tuning;
			Tuning.MinDistance = 1200.f;
			Tuning.NearPitch = 47.f;
			const auto In = StepZoom(Tuning.MinDistance, 4.f, Tuning);
			const auto Mid = PoseForDistance(In, Tuning);
			TestTrue(TEXT("part way"), Mid.ShoulderWeight > 0.4f && Mid.ShoulderWeight < 0.6f);
			const auto Out = StepZoom(StepZoom(In, 2.f, Tuning), -2.f, Tuning);
			TestEqual(TEXT("same blend"), PoseForDistance(Out, Tuning).ShoulderWeight, Mid.ShoulderWeight, 1e-5f);
			TestEqual(TEXT("saved pitch"), PoseForDistance(Tuning.MinDistance, Tuning).Pitch, -47.f);
		});

		It("does not toggle the cursor on a single reversed notch at either threshold", [this]()
		{
			const FCameraRigTuning Tuning;
			const auto End = Tuning.ShoulderDistance;
			const auto One = StepZoom(End, -1.f, Tuning);
			const auto Two = StepZoom(One, -1.f, Tuning);
			TestTrue(TEXT("enters at closest"), UsesShoulderInput(End, false, Tuning));
			TestTrue(TEXT("stays in"), UsesShoulderInput(One, true, Tuning));
			TestFalse(TEXT("leaves"), UsesShoulderInput(Two, true, Tuning));
			TestFalse(TEXT("stays out"), UsesShoulderInput(One, false, Tuning));
			const auto Entry = StepZoom(End, -0.25f, Tuning);
			TestTrue(TEXT("just entered"), UsesShoulderInput(Entry, false, Tuning));
			TestTrue(TEXT("still in"), UsesShoulderInput(StepZoom(Entry, -1.f, Tuning), true, Tuning));
		});

		It("clamps free look and blends it away on the way out", [this]()
		{
			const FCameraRigTuning Tuning;
			TestEqual(TEXT("up"), PoseForDistance(380.f, Tuning, 80.f).Pitch, 35.f);
			TestEqual(TEXT("down"), PoseForDistance(380.f, Tuning, -90.f).Pitch, -60.f);
			TestEqual(TEXT("farm"), PoseForDistance(1000.f, Tuning, 35.f).Pitch, -50.f);
		});
	});

	Describe("Easing", [this]()
	{
		It("closes the same share of the gap at 30 and at 144 frames per second", [this]()
		{
			auto Slow = 1000.f;
			for (int32 Frame = 0; Frame < 30; ++Frame) Slow = EaseTowards(Slow, 3000.f, 8.f, 1.f / 30.f);
			auto Fast = 1000.f;
			for (int32 Frame = 0; Frame < 144; ++Frame) Fast = EaseTowards(Fast, 3000.f, 8.f, 1.f / 144.f);
			TestEqual(TEXT("one second either way"), Slow, Fast, 0.5f);
			TestTrue(TEXT("nearly there after a second"), FMath::Abs(Slow - 3000.f) < 2.f);
		});

		It("never overshoots, and stays put with no time", [this]()
		{
			TestTrue(TEXT("huge step lands at most on the target"), EaseTowards(0.f, 10.f, 8.f, 100.f) <= 10.f);
			TestEqual(TEXT("no time"), EaseTowards(5.f, 10.f, 8.f, 0.f), 5.f);
		});

		It("turns the short way round across 180 degrees", [this]()
		{
			const float Eased = EaseAngleTowards(170.f, -170.f, 10.f, 1.f / 60.f);
			TestTrue(FString::Printf(TEXT("from 170 towards -170 goes up through 180 (got %.2f)"), Eased), Eased > 170.f || Eased < -170.f);
			TestTrue(TEXT("normalized"), Eased > -180.f && Eased <= 180.f);
		});
	});

	Describe("Yaw steps", [this]()
	{
		It("turn by one step per press and wrap", [this]()
		{
			const FCameraRigTuning Tuning;
			TestEqual(TEXT("one press right"), StepYaw(-45.f, 1, Tuning), 0.f);
			TestEqual(TEXT("one press left"), StepYaw(-45.f, -1, Tuning), -90.f);
			TestEqual(TEXT("wraps past 180"), StepYaw(180.f, 1, Tuning), -135.f);
			float Yaw = Tuning.StartYaw;
			for (int32 Press = 0; Press < 8; ++Press) Yaw = StepYaw(Yaw, 1, Tuning);
			TestEqual(TEXT("eight presses go all the way round"), Yaw, static_cast<float>(FRotator::NormalizeAxis(Tuning.StartYaw)), 1e-3f);
		});

		It("land on the step grid again after a drag", [this]()
		{
			const FCameraRigTuning Tuning;
			const float Yaw = StepYaw(-31.f, 1, Tuning);
			TestEqual(TEXT("snapped to a multiple of the step"), FMath::Fmod(FMath::Abs(Yaw), Tuning.YawStep), 0.f, 1e-3f);
		});
	});

	Describe("Indoors", [this]()
	{
		It("brings only the shoulder view closer", [this]()
		{
			const FCameraRigTuning Tuning;
			const auto Shoulder = PoseForDistance(Tuning.ShoulderDistance, Tuning);
			const auto Farm = PoseForDistance(Tuning.StartDistance, Tuning);
			TestEqual(TEXT("Shoulder, indoors"), IndoorArmLength(Shoulder, 1.f, Tuning), Tuning.IndoorShoulderDistance, 1e-2f);
			TestEqual(TEXT("Shoulder, outside"), IndoorArmLength(Shoulder, 0.f, Tuning), Tuning.ShoulderDistance, 1e-2f);
			TestEqual(TEXT("From above, indoors"), IndoorArmLength(Farm, 1.f, Tuning), Farm.ArmLength, 1e-2f);
		});
	});
}

#endif
