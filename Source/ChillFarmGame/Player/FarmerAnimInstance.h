#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"

#include "TileFarming.h"

#include "FarmerAnimInstance.generated.h"

class UAnimMontage;
class UAnimSequenceBase;
class UCharacterMovementComponent;
class USkeletalMesh;


// Base class for the farmer's stylized Animation Blueprint (ABP_Farmer_Stylized).
//
// Works out what the AnimGraph reads: GroundSpeed drives the walk/run blend space, bShouldMove switches
// Idle and Walk / Run, bIsFalling and Velocity the jump states. Farm actions play once on the graph's
// DefaultSlot, over the locomotion, and stop as soon as the farmer walks off.
//
// The clips and the blend space speeds fit the skeleton's own legs. A mesh of the same skeleton with shorter
// or longer legs covers less or more ground per stride, so while it walks or runs the whole animation is
// played faster or slower by the ratio, which keeps its planted foot still without touching shared assets.
// The instance owns the component's GlobalAnimRateScale for this.
UCLASS()
class CHILLFARMGAME_API UFarmerAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// Plays the clip for a farm action that was just done. False when the action has no clip.
	bool PlayFarmAction(TileFarming::EFarmAction InAction);

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	UAnimSequenceBase* GetActionAnim(TileFarming::EFarmAction InAction) const;
	void UpdateStrideRate();

protected:
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Locomotion")
	FVector Velocity = FVector::ZeroVector;

	// Horizontal speed, cm/s.
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Locomotion")
	float GroundSpeed = 0.f;

	// Moving and still pushing on (keys or a click-to-move path): false while sliding to a stop, so the idle
	// comes in as the farmer brakes.
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Locomotion")
	bool bShouldMove = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Locomotion")
	bool bIsFalling = false;

	// Below this ground speed (cm/s) the farmer counts as standing.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion", meta = (ClampMin = "0"))
	float MoveSpeedThreshold = 3.f;

	UPROPERTY(EditDefaultsOnly, Category = "Farm Actions")
	TObjectPtr<UAnimSequenceBase> HarvestAnim;

	UPROPERTY(EditDefaultsOnly, Category = "Farm Actions")
	TObjectPtr<UAnimSequenceBase> TillAnim;

	UPROPERTY(EditDefaultsOnly, Category = "Farm Actions")
	TObjectPtr<UAnimSequenceBase> PlantAnim;

	UPROPERTY(EditDefaultsOnly, Category = "Farm Actions")
	TObjectPtr<UAnimSequenceBase> WaterAnim;

	// Blend in and out of an action, seconds.
	UPROPERTY(EditDefaultsOnly, Category = "Farm Actions", meta = (ClampMin = "0"))
	float ActionBlendTime = 0.2f;

	// The AnimGraph's Slot node the actions play on.
	UPROPERTY(EditDefaultsOnly, Category = "Farm Actions")
	FName ActionSlot = TEXT("DefaultSlot");

private:
	TWeakObjectPtr<UCharacterMovementComponent> Movement;
	TWeakObjectPtr<UAnimMontage> ActionMontage;

	// Skeleton leg length over this mesh's: 1 for the farmer the clips were made on.
	float StrideRate = 1.f;
	// The mesh StrideRate was worked out for.
	TWeakObjectPtr<const USkeletalMesh> StrideMesh;
};
