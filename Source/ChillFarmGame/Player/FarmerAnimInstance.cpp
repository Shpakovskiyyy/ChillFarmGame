#include "FarmerAnimInstance.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"


bool UFarmerAnimInstance::PlayFarmAction(TileFarming::EFarmAction InAction)
{
	UAnimSequenceBase* Anim = GetActionAnim(InAction);
	if (!Anim) return false;

	UAnimMontage* Montage = PlaySlotAnimationAsDynamicMontage(Anim, ActionSlot, ActionBlendTime, ActionBlendTime);
	ActionMontage = Montage;
	return Montage != nullptr;
}

void UFarmerAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	const auto* Character = Cast<ACharacter>(TryGetPawnOwner());
	Movement = Character ? Character->GetCharacterMovement() : nullptr;
}

void UFarmerAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const UCharacterMovementComponent* MovementComp = Movement.Get();
	if (!MovementComp)
	{
		// Editor previews and pawns without a character movement stand still.
		Velocity = FVector::ZeroVector;
		GroundSpeed = 0.f;
		bShouldMove = false;
		bIsFalling = false;
		return;
	}

	Velocity = MovementComp->Velocity;
	GroundSpeed = Velocity.Size2D();
	// Click-to-move steers through path following, which leaves the input acceleration at zero: its requested
	// velocity counts as pushing on too.
	const bool bPushing = !MovementComp->GetCurrentAcceleration().IsNearlyZero() || !MovementComp->GetLastUpdateRequestedVelocity().IsNearlyZero();
	bShouldMove = GroundSpeed > MoveSpeedThreshold && bPushing;
	bIsFalling = MovementComp->IsFalling();

	// Walking off cuts the action short rather than sliding the farmer along in it.
	UAnimMontage* Montage = ActionMontage.Get();
	if (bShouldMove && Montage && Montage_IsPlaying(Montage)) Montage_Stop(ActionBlendTime, Montage);
}

UAnimSequenceBase* UFarmerAnimInstance::GetActionAnim(TileFarming::EFarmAction InAction) const
{
	switch (InAction)
	{
		case TileFarming::EFarmAction::Harvest: return HarvestAnim;
		case TileFarming::EFarmAction::Till:    return TillAnim;
		case TileFarming::EFarmAction::Plant:   return PlantAnim;
		case TileFarming::EFarmAction::Water:   return WaterAnim;
		default:                                return nullptr;
	}
}
