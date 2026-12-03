#include "CameraRigRules.h"

namespace CameraRigRules
{
	namespace
	{
		float ClampDistance(float InDistance, const FCameraRigTuning& InTuning)
		{
			const float Near = FMath::Min(InTuning.MinDistance, InTuning.MaxDistance);
			const float Far = FMath::Max(InTuning.MinDistance, InTuning.MaxDistance);
			return FMath::Clamp(InDistance, Near, Far);
		}
	}

	float StepZoom(float InDistance, float InNotches, const FCameraRigTuning& InTuning)
	{
		const float Step = FMath::Max(InTuning.ZoomStep, 1.001f);
		return ClampDistance(InDistance * FMath::Pow(Step, -InNotches), InTuning);
	}

	float ZoomAlpha(float InDistance, const FCameraRigTuning& InTuning)
	{
		const float Range = InTuning.MaxDistance - InTuning.MinDistance;
		if (FMath::IsNearlyZero(Range)) return 0.f;
		return FMath::Clamp((InDistance - InTuning.MinDistance) / Range, 0.f, 1.f);
	}

	float PitchForDistance(float InDistance, const FCameraRigTuning& InTuning)
	{
		return FMath::Lerp(InTuning.NearPitch, InTuning.FarPitch, ZoomAlpha(InDistance, InTuning));
	}

	float EaseTowards(float InCurrent, float InTarget, float InSpeed, float InDeltaSeconds)
	{
		const float Closed = 1.f - FMath::Exp(-FMath::Max(InSpeed, 0.f) * FMath::Max(InDeltaSeconds, 0.f));
		return InCurrent + (InTarget - InCurrent) * Closed;
	}

	float EaseAngleTowards(float InCurrent, float InTarget, float InSpeed, float InDeltaSeconds)
	{
		const float Delta = FMath::FindDeltaAngleDegrees(InCurrent, InTarget);
		return FRotator::NormalizeAxis(EaseTowards(InCurrent, InCurrent + Delta, InSpeed, InDeltaSeconds));
	}

	float StepYaw(float InTargetYaw, int32 InSteps, const FCameraRigTuning& InTuning)
	{
		const float Step = FMath::Clamp(InTuning.YawStep, 1.f, 180.f);
		const float Snapped = FMath::RoundToFloat(InTargetYaw / Step) * Step;
		return FRotator::NormalizeAxis(Snapped + Step * InSteps);
	}
}
