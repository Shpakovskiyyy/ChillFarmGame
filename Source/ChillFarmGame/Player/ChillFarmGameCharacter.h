#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"

#include "CameraRigRules.h"
#include "FarmerLook.h"

#include "ChillFarmGameCharacter.generated.h"

class UAnimInstance;
class UCameraComponent;
class UFarmerBodyComponent;
class UHeldToolComponent;
class UNavigationInvokerComponent;
class USkeletalMeshComponent;
class USpringArmComponent;
struct FOnAttributeChangeData;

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
class AChillFarmGameCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AChillFarmGameCharacter();

	// The controller's: the body only wears it. Null while nobody controls it.
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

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

	// In a house the shoulder view stands closer and stays within the walls.
	void SetIndoors(bool bInIndoors) { bIndoors = bInIndoors; }
	float GetLookDegreesPerUnit() const { return CameraRig.LookDegreesPerUnit; }

	// The yaw the camera is looking along now, in degrees: the movement keys are relative to it.
	float GetCameraYaw() const { return CurrentYaw; }

	UCameraComponent* GetCameraComponent() const { return CameraComponent; }
	UHeldToolComponent* GetHeldTool() const { return HeldTool; }

	// Puts the farmer's parts together; what the player cannot wear is replaced (FarmerLooks::Resolve). The one
	// way to change how the player looks: the selection screen and the save use it too.
	void ApplyLook(const FFarmerLook& InLook);
	// Any look as given, villagers' parts included, for checks.
	void WearUnchecked(const FFarmerLook& InLook);
	// The one-piece farmer the game had before (it has no hand sockets, so it shows no tool).
	void ShowOriginalFarmer();
	const FFarmerLook& GetLook() const { return Look; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;

	// The walking speed is the one the pawn was made with times the farmer's MoveSpeedMultiplier.
	void HandleMoveSpeedChanged(const FOnAttributeChangeData& InChange);
	void ApplyMoveSpeed(float InMultiplier);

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

	// The pack BP_CFG_Character wears, kept for bodies without straps.
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMesh> OwnPack;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Appearance)
	TObjectPtr<UFarmerBodyComponent> FarmerBody;

	// What the farmer wears when play starts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Appearance)
	FFarmerLook Look;

	// The tool in the farmer's hand, on the body mesh's hand sockets.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Appearance)
	TObjectPtr<UHeldToolComponent> HeldTool;

	// The animation set the farmer starts with.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Animation)
	EFarmerAnimStyle AnimStyle = EFarmerAnimStyle::Stylized;

	UPROPERTY(EditDefaultsOnly, Category = Animation)
	TSubclassOf<UAnimInstance> StylizedAnimClass;

	UPROPERTY(EditDefaultsOnly, Category = Animation)
	TSubclassOf<UAnimInstance> ClassicAnimClass;

private:
	// The pack and the tool hang from sockets of the body mesh: take them again after it changes.
	void HandleBodyChanged();

private:
	// Taken from the movement component when the pawn is first possessed.
	float BaseWalkSpeed = 0.f;

	float TargetDistance = 0.f;
	float CurrentDistance = 0.f;
	float TargetYaw = 0.f;
	float CurrentYaw = 0.f;
	float LookPitch = CameraRigRules::ShoulderPitch;
	float ShoulderWeight = 0.f;
	bool bShoulderInput = false;
	bool bIndoors = false;
	float IndoorWeight = 0.f;
	float FarmingLagSpeed = 0.f;
};
