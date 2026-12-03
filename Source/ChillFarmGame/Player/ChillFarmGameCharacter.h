#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "CameraRigRules.h"

#include "ChillFarmGameCharacter.generated.h"

class UCameraComponent;
class USkeletalMeshComponent;
class USpringArmComponent;

UCLASS(Blueprintable)
class AChillFarmGameCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AChillFarmGameCharacter();

	// Opens the backpack flap: 0 = closed, 1 = fully open (e.g. ease it over time when the inventory opens).
	UFUNCTION(BlueprintCallable, Category = Backpack)
	void SetBackpackOpenAmount(float OpenAmount);

	// Camera rig input from the controller. Notches > 0 zoom in.
	void AddCameraZoom(float InNotches);
	// Turns the camera by whole Q/E steps (positive: clockwise seen from above).
	void StepCameraYaw(int32 InSteps);
	// Turns the camera by a middle-mouse drag (mouse units).
	void DragCameraYaw(float InMouseDelta);

	// The yaw the camera is looking along now, in degrees: the movement keys are relative to it.
	float GetCameraYaw() const { return CurrentYaw; }

	UCameraComponent* GetCameraComponent() const { return CameraComponent; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Puts the arm where the eased distance and yaw say.
	void ApplyCameraRig();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera)
	UCameraComponent* CameraComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera)
	USpringArmComponent* SpringArm;

	// The tilted three-quarter view: zoom range, tilt, Q/E step and easing.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Camera)
	FCameraRigTuning CameraRig;

	// Worn on the body mesh's BackpackSocket; its own anim (e.g. the flap opening) runs independently.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Appearance)
	USkeletalMeshComponent* BackpackMesh;

private:
	float TargetDistance = 0.f;
	float CurrentDistance = 0.f;
	float TargetYaw = 0.f;
	float CurrentYaw = 0.f;
};
