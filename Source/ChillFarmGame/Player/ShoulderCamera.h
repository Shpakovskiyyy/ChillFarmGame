#pragma once

#include "CoreMinimal.h"

// Where the camera stands relative to the farmer. Plain values, no engine reflection: the camera
// code mixes poses, it does not store them as assets.
struct FShoulderCameraPose
{
	float ArmLength = 1000.f;
	float Pitch = -50.f;
	float SideOffset = 0.f;
	float Lift = 0.f;
	float FieldOfView = 55.f;
	float ShoulderWeight = 0.f;
};

// Pure rules for blending the three-quarter view and the low view behind the farmer. The rules
// never touch the camera component; the caller keeps the alpha and the pose.
namespace ShoulderCamera
{
	// How long a full trip from the three-quarter view to the shoulder view takes, in seconds.
	inline constexpr float BlendSeconds = 0.4f;

	// Moves alpha towards 1 when bInShoulder, towards 0 otherwise, by 1/BlendSeconds per second,
	// clamped to 0..1. A negative delta counts as 0, so the blend never runs backwards on its own.
	CHILLFARMGAME_API float StepBlend(float InAlpha, bool bInShoulder, float InDeltaSeconds);

	// Mixes the two poses: alpha is clamped to 0..1, smoothed with 3a^2 - 2a^3 so both ends are
	// gentle, then every field of InFar is lerped towards the same field of InNear.
	CHILLFARMGAME_API FShoulderCameraPose Blend(const FShoulderCameraPose& InFar,
		const FShoulderCameraPose& InNear, float InAlpha);
}
