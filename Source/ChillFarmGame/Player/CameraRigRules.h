#pragma once

#include "CoreMinimal.h"
#include "ShoulderCamera.h"

#include "CameraRigRules.generated.h"

// The tilted three-quarter camera's tuning: how far it zooms, how it tilts with the zoom, how fast it
// eases. The character carries one (AChillFarmGameCharacter::CameraRig).
USTRUCT(BlueprintType)
struct FCameraRigTuning
{
	GENERATED_BODY()

	// Arm lengths for the farming view (cm). Zooming closer than MinDistance lowers the view.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom", meta = (ClampMin = "100"))
	float MinDistance = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom", meta = (ClampMin = "100"))
	float MaxDistance = 3600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom", meta = (ClampMin = "100"))
	float StartDistance = 2000.f;

	// Each wheel notch multiplies the distance by this (or divides it), so a notch feels the same near and far.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zoom", meta = (ClampMin = "1.01"))
	float ZoomStep = 1.15f;

	// The close end of the same wheel range, looking over the farmer's right shoulder.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoulder", meta = (ClampMin = "100"))
	float ShoulderDistance = 380.f;

	// The same in a room, where the walls are near.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoulder", meta = (ClampMin = "100"))
	float IndoorShoulderDistance = 260.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoulder")
	float ShoulderSide = 84.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoulder")
	float ShoulderLift = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoulder", meta = (ClampMin = "40", ClampMax = "110"))
	float ShoulderFov = 78.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoulder")
	float LookDegreesPerUnit = 0.18f;

	// Pitch below the horizon (degrees) at the near and the far end: a little flatter close up, so the
	// farmer is seen more from the side; steeper far out, so the terraces read as a map.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Angle", meta = (ClampMin = "10", ClampMax = "89"))
	float NearPitch = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Angle", meta = (ClampMin = "10", ClampMax = "89"))
	float FarPitch = 60.f;

	// The yaw the camera starts at, and how far one Q/E press turns it (degrees).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Angle")
	float StartYaw = -45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Angle", meta = (ClampMin = "1", ClampMax = "180"))
	float YawStep = 45.f;

	// Degrees of yaw per unit of mouse movement while the middle button drags.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Angle")
	float DragYawPerUnit = 0.35f;

	// How quickly distance and yaw ease towards their targets (1/s; higher is snappier).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smoothing", meta = (ClampMin = "0.1"))
	float ZoomEaseSpeed = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smoothing", meta = (ClampMin = "0.1"))
	float YawEaseSpeed = 10.f;
};

// The camera rig's maths, without a world (CameraRigSpec).
namespace CameraRigRules
{
	// The distance after InNotches wheel notches (positive zooms in), kept within the tuning's range.
	float StepZoom(float InDistance, float InNotches, const FCameraRigTuning& InTuning);

	// Where the zoom sits in the farming range: 0 at or below MinDistance, 1 at MaxDistance.
	float ZoomAlpha(float InDistance, const FCameraRigTuning& InTuning);

	// The farming pitch below the horizon for a distance, in degrees (positive).
	float PitchForDistance(float InDistance, const FCameraRigTuning& InTuning);

	// Signed pitch in degrees. Looking around changes only the close end of the blend.
	inline constexpr float ShoulderPitch = -10.f;
	float ClampLookPitch(float InPitch);
	FShoulderCameraPose PoseForDistance(float InDistance, const FCameraRigTuning& InTuning,
		float InLookPitch = ShoulderPitch);

	// The arm for a pose while InIndoorWeight (0..1) of the way indoors. Only the shoulder view comes closer.
	float IndoorArmLength(const FShoulderCameraPose& InPose, float InIndoorWeight, const FCameraRigTuning& InTuning);

	// Separate thresholds on the eased zoom keep a single reversed notch from switching back.
	bool UsesShoulderInput(float InDistance, bool bInShoulder, const FCameraRigTuning& InTuning);

	// Frame-rate independent easing: the share of the gap closed after InDeltaSeconds is the same
	// whether it is taken in one step or many.
	float EaseTowards(float InCurrent, float InTarget, float InSpeed, float InDeltaSeconds);

	// The same for an angle in degrees, taking the short way round. The result is in (-180, 180].
	float EaseAngleTowards(float InCurrent, float InTarget, float InSpeed, float InDeltaSeconds);

	// The yaw target after InSteps Q/E presses (positive turns clockwise seen from above), snapped to
	// the step grid so presses during a drag land on a clean angle again. In (-180, 180].
	float StepYaw(float InTargetYaw, int32 InSteps, const FCameraRigTuning& InTuning);
}
