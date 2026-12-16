#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "CameraRigRules.h"

#include "ChillFarmGameCharacter.generated.h"

class UAnimInstance;
class UCameraComponent;
class UNavigationInvokerComponent;
class USkeletalMeshComponent;
class USpringArmComponent;

namespace TileFarming { enum class EFarmAction : uint8; }


// The farmer's animation sets.
UENUM()
enum class EFarmerAnimStyle : uint8
{
	// Bouncy cartoon locomotion with farm action clips (ABP_Farmer_Stylized).
	Stylized,
	// The first set, from the UE mannequin (ABP_Farmer). Plays no farm actions.
	Classic,
};


UCLASS(Blueprintable)
class AChillFarmGameCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AChillFarmGameCharacter();

	// Opens the backpack flap: 0 = closed, 1 = fully open (e.g. ease it over time when the inventory opens).
	UFUNCTION(BlueprintCallable, Category = Backpack)
	void SetBackpackOpenAmount(float OpenAmount);

	// Switches the animation set; also from the console: CFG.Farmer.AnimStyle stylized|classic.
	void SetAnimStyle(EFarmerAnimStyle InStyle);
	EFarmerAnimStyle GetAnimStyle() const { return AnimStyle; }

	// Plays the animation for a farm action that was just done, when the current set has one.
	void PlayFarmAction(TileFarming::EFarmAction InAction);

	// Camera rig input from the controller. Notches > 0 zoom in.
	void AddCameraZoom(float InNotches);
	// Turns the camera by whole Q/E steps (positive: clockwise seen from above).
	void StepCameraYaw(int32 InSteps);
	// Turns the camera by a middle-mouse drag (mouse units).
	void DragCameraYaw(float InMouseDelta);
	// Free look at the close end. Positive deltas turn right and up, in degrees.
	void LookOverShoulder(float InYaw, float InPitch);
	bool UsesShoulderInput() const { return bShoulderInput; }
	float GetShoulderWeight() const { return ShoulderWeight; }
	float GetLookDegreesPerUnit() const { return CameraRig.LookDegreesPerUnit; }

	// The yaw the camera is looking along now, in degrees: the movement keys are relative to it.
	float GetCameraYaw() const { return CurrentYaw; }

	UCameraComponent* GetCameraComponent() const { return CameraComponent; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Puts the arm where the eased distance and yaw say.
	void ApplyCameraRig();

protected:
	// Only the ground around the farmer needs paths.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Navigation)
	TObjectPtr<UNavigationInvokerComponent> NavigationInvoker;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera)
	UCameraComponent* CameraComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera)
	USpringArmComponent* SpringArm;

	// The farming and shoulder views share one zoom range and yaw.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Camera)
	FCameraRigTuning CameraRig;

	// Worn on the body mesh's BackpackSocket; its own anim (e.g. the flap opening) runs independently.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Appearance)
	USkeletalMeshComponent* BackpackMesh;

	// The animation set the farmer starts with.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Animation)
	EFarmerAnimStyle AnimStyle = EFarmerAnimStyle::Stylized;

	UPROPERTY(EditDefaultsOnly, Category = Animation)
	TSubclassOf<UAnimInstance> StylizedAnimClass;

	UPROPERTY(EditDefaultsOnly, Category = Animation)
	TSubclassOf<UAnimInstance> ClassicAnimClass;

private:
	float TargetDistance = 0.f;
	float CurrentDistance = 0.f;
	float TargetYaw = 0.f;
	float CurrentYaw = 0.f;
	float LookPitch = CameraRigRules::ShoulderPitch;
	float ShoulderWeight = 0.f;
	bool bShoulderInput = false;
	float FarmingLagSpeed = 0.f;
};
