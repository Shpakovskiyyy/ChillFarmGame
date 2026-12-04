#include "FarmerAnimInstance.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"


namespace
{
	// Thigh plus shin in a reference pose: the lengths of the knee's and the ankle's offsets from their parents.
	float LegLength(const FReferenceSkeleton& InBones)
	{
		float Length = 0.f;
		for (const FName Bone : { FName(TEXT("calf_l")), FName(TEXT("foot_l")) })
		{
			const int32 Index = InBones.FindBoneIndex(Bone);
			if (Index == INDEX_NONE) return 0.f;
			Length += InBones.GetRefBonePose()[Index].GetTranslation().Size();
		}
		return Length;
	}
}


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

	// The mesh can be swapped under a running instance, and a new instance inherits the rate the last one left on
	// the component: follow the mesh and always write. Only the walk and run depend on the legs; idle, jumps and
	// farm actions play as authored.
	USkeletalMeshComponent* Component = GetSkelMeshComponent();
	if (StrideMesh.Get() != Component->GetSkeletalMeshAsset()) UpdateStrideRate();
	Component->GlobalAnimRateScale = bShouldMove && !bIsFalling ? StrideRate : 1.f;

	// Walking off cuts the action short rather than sliding the farmer along in it.
	UAnimMontage* Montage = ActionMontage.Get();
	if (bShouldMove && Montage && Montage_IsPlaying(Montage)) Montage_Stop(ActionBlendTime, Montage);
}

void UFarmerAnimInstance::UpdateStrideRate()
{
	const USkeletalMesh* Mesh = GetSkelMeshComponent()->GetSkeletalMeshAsset();
	StrideMesh = Mesh;

	const float MeshLeg = Mesh ? LegLength(Mesh->GetRefSkeleton()) : 0.f;
	const float SkeletonLeg = CurrentSkeleton ? LegLength(CurrentSkeleton->GetReferenceSkeleton()) : 0.f;
	StrideRate = MeshLeg > 0.f && SkeletonLeg > 0.f ? SkeletonLeg / MeshLeg : 1.f;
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
