#include "ShoulderCamera.h"

namespace ShoulderCamera
{
	float StepBlend(float InAlpha, bool bInShoulder, float InDeltaSeconds)
	{
		const float Clamped = FMath::Clamp(InAlpha, 0.f, 1.f);
		const float Rate = 1.f / BlendSeconds;
		const float Target = bInShoulder ? 1.f : 0.f;
		const float Step = Rate * FMath::Max(0.f, InDeltaSeconds);
		if (bInShoulder) return FMath::Min(Target, Clamped + Step);
		return FMath::Max(Target, Clamped - Step);
	}

	FShoulderCameraPose Blend(const FShoulderCameraPose& InFar, const FShoulderCameraPose& InNear, float InAlpha)
	{
		const float A = FMath::Clamp(InAlpha, 0.f, 1.f);
		// Smoothstep: flat at both ends so the blend starts and lands gently.
		const float S = A * A * (3.f - 2.f * A);

		FShoulderCameraPose Result;
		Result.ArmLength = FMath::Lerp(InFar.ArmLength, InNear.ArmLength, S);
		Result.Pitch = FMath::Lerp(InFar.Pitch, InNear.Pitch, S);
		Result.SideOffset = FMath::Lerp(InFar.SideOffset, InNear.SideOffset, S);
		return Result;
	}
}
