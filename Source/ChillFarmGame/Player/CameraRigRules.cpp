#include "CameraRigRules.h"

namespace CameraRigRules
{
	namespace
	{
		float ClampDistance(float InDistance, const FCameraRigTuning& InTuning)
		{
			const auto Near = FMath::Min3(InTuning.ShoulderDistance, InTuning.MinDistance, InTuning.MaxDistance);
			const auto Far = FMath::Max(InTuning.MinDistance, InTuning.MaxDistance);
			return FMath::Clamp(InDistance, Near, Far);
		}
	}

	float StepZoom(float InDistance, float InNotches, const FCameraRigTuning& InTuning)
	{
		constexpr float MinZoomStepMultiplier = 1.001f;
		const auto Step = FMath::Max(InTuning.ZoomStep, MinZoomStepMultiplier);
		return ClampDistance(InDistance * FMath::Pow(Step, -InNotches), InTuning);
	}

	float ZoomAlpha(float InDistance, const FCameraRigTuning& InTuning)
	{
		const auto Range = InTuning.MaxDistance - InTuning.MinDistance;
		if (FMath::IsNearlyZero(Range)) return 0.f;
		return FMath::Clamp((InDistance - InTuning.MinDistance) / Range, 0.f, 1.f);
	}

	float PitchForDistance(float InDistance, const FCameraRigTuning& InTuning)
	{
		return FMath::Lerp(InTuning.NearPitch, InTuning.FarPitch, ZoomAlpha(InDistance, InTuning));
	}

	float ClampLookPitch(float InPitch)
	{
		constexpr float MinLookPitchDegrees = -60.f;
		constexpr float MaxLookPitchDegrees = 35.f;
		return FMath::Clamp(InPitch, MinLookPitchDegrees, MaxLookPitchDegrees);
	}

	FShoulderCameraPose PoseForDistance(float InDistance, const FCameraRigTuning& InTuning, float InLookPitch)
	{
		const auto Distance = ClampDistance(InDistance, InTuning);
		const auto Near = InTuning.MinDistance;
		const FShoulderCameraPose Farm{ FMath::Max(Near, Distance), -PitchForDistance(Distance, InTuning) };
		if (Distance >= Near) return Farm;

		// Wheel steps multiply distance. Blend in notch space so both ends get the same gentle landing.
		const auto Alpha = FMath::Loge(Near / Distance) / FMath::Loge(Near / InTuning.ShoulderDistance);
		const FShoulderCameraPose Shoulder{ InTuning.ShoulderDistance, ClampLookPitch(InLookPitch),
			InTuning.ShoulderSide, InTuning.ShoulderLift, InTuning.ShoulderFov, 1.f };
		return ShoulderCamera::Blend(Farm, Shoulder, Alpha);
	}

	float IndoorArmLength(const FShoulderCameraPose& InPose, float InIndoorWeight, const FCameraRigTuning& InTuning)
	{
		const auto Closer = FMath::Min(InPose.ArmLength, InTuning.IndoorShoulderDistance);
		return FMath::Lerp(InPose.ArmLength, Closer, FMath::Clamp(InIndoorWeight, 0.f, 1.f) * InPose.ShoulderWeight);
	}

	bool UsesShoulderInput(float InDistance, bool bInShoulder, const FCameraRigTuning& InTuning)
	{
		if (InDistance >= InTuning.MinDistance) return false;
		// Allow a little room for the exponential ease, which only approaches its target.
		constexpr float ShoulderInputExitNotches = 1.5f;
		constexpr float ShoulderInputEnterNotches = 0.25f;
		const auto Notches = bInShoulder ? ShoulderInputExitNotches : ShoulderInputEnterNotches;
		return InDistance <= StepZoom(InTuning.ShoulderDistance, -Notches, InTuning);
	}

	float EaseTowards(float InCurrent, float InTarget, float InSpeed, float InDeltaSeconds)
	{
		const auto Closed = 1.f - FMath::Exp(-FMath::Max(InSpeed, 0.f) * FMath::Max(InDeltaSeconds, 0.f));
		return InCurrent + (InTarget - InCurrent) * Closed;
	}

	float EaseAngleTowards(float InCurrent, float InTarget, float InSpeed, float InDeltaSeconds)
	{
		const auto Delta = FMath::FindDeltaAngleDegrees(InCurrent, InTarget);
		return FRotator::NormalizeAxis(EaseTowards(InCurrent, InCurrent + Delta, InSpeed, InDeltaSeconds));
	}

	float StepYaw(float InTargetYaw, int32 InSteps, const FCameraRigTuning& InTuning)
	{
		constexpr float MaxYawStepDegrees = 180.f;
		const auto Step = FMath::Clamp(InTuning.YawStep, 1.f, MaxYawStepDegrees);
		const auto Snapped = FMath::RoundToFloat(InTargetYaw / Step) * Step;
		return FRotator::NormalizeAxis(Snapped + Step * InSteps);
	}
}
