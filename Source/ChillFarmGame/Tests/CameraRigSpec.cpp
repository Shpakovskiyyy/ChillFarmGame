// Specs for the three-quarter camera's maths (CameraRigRules): zoom steps and range, tilt with the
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
			const float Start = 2000.f;
			const float In = StepZoom(Start, 1.f, Tuning);
			TestTrue(TEXT("a positive notch zooms in"), In < Start);
			TestEqual(TEXT("by the step"), Start / In, Tuning.ZoomStep, 1e-3f);
			TestEqual(TEXT("in then out returns"), StepZoom(In, -1.f, Tuning), Start, 1e-2f);
		});

		It("stays within the range however far it is pushed", [this]()
		{
			const FCameraRigTuning Tuning;
			TestEqual(TEXT("all the way in"), StepZoom(2000.f, 100.f, Tuning), Tuning.MinDistance);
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

	Describe("Easing", [this]()
	{
		It("closes the same share of the gap at 30 and at 144 frames per second", [this]()
		{
			float Slow = 1000.f;
			for (int32 Frame = 0; Frame < 30; ++Frame) Slow = EaseTowards(Slow, 3000.f, 8.f, 1.f / 30.f);
			float Fast = 1000.f;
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
}

#endif
