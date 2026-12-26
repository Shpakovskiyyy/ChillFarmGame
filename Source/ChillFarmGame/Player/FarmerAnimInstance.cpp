#include "FarmerAnimInstance.h"

#include "HeldToolComponent.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"


namespace
{
	// Thigh plus shin in a reference pose: the lengths of the knee's and the ankle's offsets from their parents.
	float LegLength(const FReferenceSkeleton& InBones)
	{
		auto Length = 0.f;
		for (const auto Bone :{ FName(TEXT("calf_l")), FName(TEXT("foot_l")) })
		{
			const int32 Index = InBones.FindBoneIndex(Bone);
			if (Index == INDEX_NONE) return 0.f;
			Length += InBones.GetRefBonePose()[Index].GetTranslation().Size();
		}
		return Length;
	}

	const TCHAR* const s_GripDigits[] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
	constexpr int32 GripFingerSections = 3;
}


bool UFarmerAnimInstance::PlayFarmAction(TileFarming::EFarmAction InAction)
{
	auto* Anim = GetActionAnim(InAction);
	if (!Anim) return false;

	auto* Montage = PlaySlotAnimationAsDynamicMontage(Anim, ActionSlot, ActionBlendTime, ActionBlendTime);
	ActionMontage = Montage;
	ActionTool = FarmTools::ToolFor(InAction);
	return Montage != nullptr;
}

void UFarmerAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	const auto* Character = Cast<ACharacter>(TryGetPawnOwner());
	Movement = Character ? Character->GetCharacterMovement() : nullptr;
}

FAnimInstanceProxy* UFarmerAnimInstance::CreateAnimInstanceProxy()
{
	return new FFarmerAnimInstanceProxy(this);
}

TOptional<EFarmTool> UFarmerAnimInstance::GetActingTool() const
{
	const auto* Montage = ActionMontage.Get();
	if (!Montage || !Montage_IsPlaying(Montage)) return {};
	return ActionTool;
}

void UFarmerAnimInstance::ReadGripPoses()
{
	const auto* Mesh = GetSkelMeshComponent()->GetSkeletalMeshAsset();
	GripMesh = Mesh;
	GripBones.Reset();
	++GripRevision;
	for (auto& Arm : ArmBones) Arm = {};

	const auto Name = Mesh ? HeldItems::GripAnimFor(Mesh->GetName()) : NAME_None;
	if (!CurrentSkeleton || Name.IsNone()) return;
	const auto Path = FString::Printf(TEXT("%s/%s.%s"), *GripAnimFolder, *Name.ToString(), *Name.ToString());
	const auto* Clip = LoadObject<UAnimSequence>(nullptr, *Path);
	if (!Clip) return;

	const auto& Skeleton = CurrentSkeleton->GetReferenceSkeleton();
	const auto& MeshSkeleton = Mesh->GetRefSkeleton();
	for (auto Hand = 0; Hand < 2; ++Hand)
	{
		const auto Bone = FName(Hand == static_cast<int32>(EFarmerHand::Right) ? TEXT("upperarm_r") : TEXT("upperarm_l"));
		const int32 Index = MeshSkeleton.FindBoneIndex(Bone);
		if (Index == INDEX_NONE) continue;

		auto Parent = FTransform::Identity;
		for (auto Up = MeshSkeleton.GetParentIndex(Index); Up != INDEX_NONE; Up = MeshSkeleton.GetParentIndex(Up))
		{
			Parent = Parent * MeshSkeleton.GetRefBonePose()[Up];
		}
		// The meshes face +Y with the arms to either side along X: a turn about Y swings an arm sideways.
		const auto Side = FMath::Sign((MeshSkeleton.GetRefBonePose()[Index] * Parent).GetLocation().X);
		const auto Right = Hand == static_cast<int32>(EFarmerHand::Right);
		ArmBones[Hand].Bone = Bone;
		ArmBones[Hand].LowerBone = Right ? TEXT("lowerarm_r") : TEXT("lowerarm_l");
		ArmBones[Hand].HandBone = Right ? TEXT("hand_r") : TEXT("hand_l");
		if (const auto* Socket = Mesh->FindSocket(Right ? TEXT("hand_r_tool") : TEXT("hand_l_tool")))
		{
			ArmBones[Hand].Socket = FTransform(Socket->RelativeRotation, Socket->RelativeLocation);
		}
		ArmBones[Hand].OutAxis = Parent.GetRotation().UnrotateVector(FVector(0.0, -Side, 0.0));
	}
	for (const auto Side : { TEXT("r"), TEXT("l") })
	{
		for (const auto* Digit : s_GripDigits)
		{
			for (auto Section = 1; Section <= GripFingerSections; ++Section)
			{
				FFarmerGripBone Finger;
				Finger.Bone = FName(FString::Printf(TEXT("%s_%02d_%s"), Digit, Section, Side));
				Finger.bLeftHand = FCString::Strcmp(Side, TEXT("l")) == 0;
				const int32 Index = Skeleton.FindBoneIndex(Finger.Bone);
				if (Index == INDEX_NONE) continue;

				FTransform Pose;
				Clip->GetBoneTransform(Pose, FSkeletonPoseBoneIndex(Index), FAnimExtractContext(0.0), false);
				Finger.Rotation = Pose.GetRotation();
				GripBones.Add(Finger);
			}
		}
	}
}

void UFarmerAnimInstance::UpdateGrip(float InDeltaSeconds)
{
	if (GripMesh.Get() != GetSkelMeshComponent()->GetSkeletalMeshAsset()) ReadGripPoses();

	const auto* Owner = GetOwningActor();
	const auto* Held = Owner ? Owner->FindComponentByClass<UHeldToolComponent>() : nullptr;
	const auto* Item = Held ? Held->GetShownItem() : nullptr;
	const auto bSwingsBoth = Item && Item->bTwoHanded && GetActingTool().IsSet();
	// The leading hand stays while the free one lets go.
	if (bSwingsBoth) Grip.MainHand = static_cast<int32>(Item->Hand);
	Grip.Reach = FMath::FInterpConstantTo(Grip.Reach, bSwingsBoth ? 1.f : 0.f, InDeltaSeconds, 1.f / GripBlendTime);
	for (auto Hand = 0; Hand < 2; ++Hand)
	{
		const auto bHolds = Item && static_cast<int32>(Item->Hand) == Hand;
		const auto Closed = bHolds ? 1.f : bSwingsBoth ? OffHandClose : 0.f;
		Grip.Weight[Hand] = FMath::FInterpConstantTo(Grip.Weight[Hand], Closed, InDeltaSeconds, 1.f / GripBlendTime);
		Grip.ArmOut[Hand] = FMath::FInterpConstantTo(Grip.ArmOut[Hand], bHolds ? Item->ArmOut + (bSwingsBoth ? Item->SwingOut : 0.f) : 0.f, InDeltaSeconds, ArmOutSpeed);
		Grip.Carry[Hand] = FMath::FInterpConstantTo(Grip.Carry[Hand], bHolds ? Item->Carry : 0.f, InDeltaSeconds, 1.f / GripBlendTime);
	}
}

void UFarmerAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	UpdateGrip(DeltaSeconds);

	const auto* MovementComp = Movement.Get();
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
	const auto bPushing = !MovementComp->GetCurrentAcceleration().IsNearlyZero() || !MovementComp->GetLastUpdateRequestedVelocity().IsNearlyZero();
	bShouldMove = GroundSpeed > MoveSpeedThreshold && bPushing;
	bIsFalling = MovementComp->IsFalling();

	// The mesh can be swapped under a running instance, and a new instance inherits the rate the last one left on
	// the component: follow the mesh and always write. Only the walk and run depend on the legs; idle, jumps and
	// farm actions play as authored.
	auto* Component = GetSkelMeshComponent();
	if (StrideMesh.Get() != Component->GetSkeletalMeshAsset()) UpdateStrideRate();
	Component->GlobalAnimRateScale = bShouldMove && !bIsFalling ? StrideRate : 1.f;

	// Walking off cuts the action short rather than sliding the farmer along in it.
	auto* Montage = ActionMontage.Get();
	if (bShouldMove && Montage && Montage_IsPlaying(Montage)) Montage_Stop(ActionBlendTime, Montage);
}

void UFarmerAnimInstance::UpdateStrideRate()
{
	const auto* Mesh = GetSkelMeshComponent()->GetSkeletalMeshAsset();
	StrideMesh = Mesh;

	const auto MeshLeg = Mesh ? LegLength(Mesh->GetRefSkeleton()) : 0.f;
	const auto SkeletonLeg = CurrentSkeleton ? LegLength(CurrentSkeleton->GetReferenceSkeleton()) : 0.f;
	StrideRate = MeshLeg > 0.f && SkeletonLeg > 0.f ? SkeletonLeg / MeshLeg : 1.f;
}

UAnimSequenceBase* UFarmerAnimInstance::GetActionAnim(TileFarming::EFarmAction InAction) const
{
	switch (InAction)
	{
		case TileFarming::EFarmAction::Pick:
		case TileFarming::EFarmAction::ClearPests:
		case TileFarming::EFarmAction::Harvest:
		case TileFarming::EFarmAction::ClearWeeds: return HarvestAnim;
		case TileFarming::EFarmAction::Till:
		case TileFarming::EFarmAction::DigUp:   return TillAnim;
		case TileFarming::EFarmAction::Plant:
		case TileFarming::EFarmAction::Fertilize: return PlantAnim;
		case TileFarming::EFarmAction::Water:   return WaterAnim;
		// Until the axe and the pickaxe have their own.
		case TileFarming::EFarmAction::Chop:
		case TileFarming::EFarmAction::Mine:    return TillAnim;
		default:                                return nullptr;
	}
}
