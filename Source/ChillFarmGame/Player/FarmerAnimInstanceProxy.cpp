#include "FarmerAnimInstanceProxy.h"

#include "FarmerAnimInstance.h"
#include "HeldToolComponent.h"

#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "TwoBoneIK.h"


namespace
{
	// Of the hand's turn about the forearm, the share the forearm takes itself.
	constexpr double ForearmShare = 0.6;

	// That share of the turn from InNeutral to InHand about the forearm, in component space.
	FQuat ForearmTwist(const FQuat& InHand, const FQuat& InNeutral, const FVector& InForearm)
	{
		FQuat Swing, Twist;
		(InHand * InNeutral.Inverse()).ToSwingTwist(InForearm.GetSafeNormal(), Swing, Twist);
		return FQuat::Slerp(FQuat::Identity, Twist, ForearmShare);
	}
}

void FFarmerAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const auto* Farmer = CastChecked<UFarmerAnimInstance>(InAnimInstance);
	if (Revision != Farmer->GetGripRevision())
	{
		Revision = Farmer->GetGripRevision();
		Bones = Farmer->GetGripBones();
		for (auto Hand = 0; Hand < 2; ++Hand) Arms[Hand] = Farmer->GetArmBone(Hand);
	}
	Grip = Farmer->GetGripState();
}

bool FFarmerAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	// Only the graph's final pose is closed; layer graphs evaluate as they are.
	const auto bIdle = Grip.Weight[0] <= 0.f && Grip.Weight[1] <= 0.f && Grip.ArmOut[0] <= 0.f && Grip.ArmOut[1] <= 0.f;
	if (InRootNode != GetRootNode() || bIdle) return false;

	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	ApplyGrip(Output.Pose);
	return true;
}

void FFarmerAnimInstanceProxy::ApplyGrip(FCompactPose& InOutPose) const
{
	const auto& Container = InOutPose.GetBoneContainer();
	for (auto Hand = 0; Hand < 2; ++Hand)
	{
		if (Grip.ArmOut[Hand] <= 0.f) continue;

		const int32 MeshIndex = Container.GetPoseBoneIndexForBoneName(Arms[Hand].Bone);
		if (MeshIndex == INDEX_NONE) continue;
		const auto Index = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!Index.IsValid()) continue;

		auto& Transform = InOutPose[Index];
		const FQuat Out(Arms[Hand].OutAxis, FMath::DegreesToRadians(Grip.ArmOut[Hand]));
		Transform.SetRotation((Out * Transform.GetRotation()).GetNormalized());
	}

	float Weight[2] = { Grip.Weight[0], Grip.Weight[1] };
	if (Grip.Reach > 0.f)
	{
		// A hand that reached the shaft closes on it fully.
		auto& Free = Weight[1 - Grip.MainHand];
		Free = FMath::Lerp(Free, 1.f, ReachForShaft(InOutPose));
	}
	for (const auto& Finger : Bones)
	{
		const auto Hand = Finger.bLeftHand ? 1 : 0;
		if (Weight[Hand] <= 0.f) continue;

		const int32 MeshIndex = Container.GetPoseBoneIndexForBoneName(Finger.Bone);
		if (MeshIndex == INDEX_NONE) continue;
		const auto Index = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!Index.IsValid()) continue;

		auto& Transform = InOutPose[Index];
		Transform.SetRotation(FQuat::Slerp(Transform.GetRotation(), Finger.Rotation, Weight[Hand]));
	}
}

float FFarmerAnimInstanceProxy::ReachForShaft(FCompactPose& InOutPose) const
{
	const auto& Main = Arms[Grip.MainHand];
	const auto& Free = Arms[1 - Grip.MainHand];
	if (!Main.Socket || !Free.Socket) return 0.f;

	const auto& Container = InOutPose.GetBoneContainer();
	const auto Find = [&Container](FName InBone)
	{
		const int32 MeshIndex = Container.GetPoseBoneIndexForBoneName(InBone);
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE)
			: Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	const auto MainHand = Find(Main.HandBone);
	const auto Upper = Find(Free.Bone);
	const auto Lower = Find(Free.LowerBone);
	const auto Hand = Find(Free.HandBone);
	if (!MainHand.IsValid() || !Upper.IsValid() || !Lower.IsValid() || !Hand.IsValid()) return 0.f;

	FCSPose<FCompactPose> Component;
	Component.InitPose(InOutPose);
	auto UpperArm = Component.GetComponentSpaceTransform(Upper);
	auto LowerArm = Component.GetComponentSpaceTransform(Lower);
	auto End = Component.GetComponentSpaceTransform(Hand);
	const auto MainGrip = *Main.Socket * Component.GetComponentSpaceTransform(MainHand);
	const auto FreeGrip = *Free.Socket * End;
	const auto Target = HeldItems::OffHandGrip(MainGrip, FreeGrip);
	const auto Shaft = MainGrip.GetUnitAxis(EAxis::Z);
	// The wrist as the clip has it.
	const auto Wrist = InOutPose[Hand].GetRotation();
	auto Desired = Free.Socket->Inverse() * Target;
	auto Turn = 0.0;
	// A fist closes on a shaft from any side: take the side that asks least of the wrist. The place moves with the
	// side, and the elbow with the place.
	for (auto Pass = 0; Pass < 3; ++Pass)
	{
		auto Shoulder = UpperArm;
		auto Elbow = LowerArm;
		auto Tip = End;
		AnimationCore::SolveTwoBoneIK(Shoulder, Elbow, Tip, LowerArm.GetLocation(), Desired.GetLocation(), false, 1.0, 1.0);
		const auto Neutral = Elbow.GetRotation() * Wrist;
		const auto Rotation = HeldItems::RollToward(Desired.GetRotation(), Neutral, Shaft);
		Desired.SetRotation(Rotation);
		Desired.SetLocation(Target.GetLocation() - Rotation.RotateVector(Free.Socket->GetLocation()));
		const auto Twist = ForearmTwist(Rotation, Neutral, Tip.GetLocation() - Elbow.GetLocation());
		Turn = FMath::RadiansToDegrees((Twist * Neutral).AngularDistance(Rotation));
	}

	const auto Length = FVector::Dist(UpperArm.GetLocation(), LowerArm.GetLocation())
		+ FVector::Dist(LowerArm.GetLocation(), End.GetLocation());
	const auto Reached = Grip.Reach * HeldItems::ReachWeight(
		FVector::Dist(UpperArm.GetLocation(), Desired.GetLocation()) / Length,
		Turn);
	if (Reached <= 0.f) return 0.f;

	const auto Effector = FMath::Lerp(End.GetLocation(), Desired.GetLocation(), static_cast<double>(Reached));
	const auto Turned = FQuat::Slerp(End.GetRotation(), Desired.GetRotation(), Reached);
	// The elbow keeps bending the way the clip bends it.
	AnimationCore::SolveTwoBoneIK(UpperArm, LowerArm, End, LowerArm.GetLocation(), Effector, false, 1.0, 1.0);
	End.SetRotation(Turned);
	// The forearm turns with the hand, as a real one does, or the whole twist pinches the wrist.
	const auto Twist = ForearmTwist(Turned, LowerArm.GetRotation() * Wrist, End.GetLocation() - LowerArm.GetLocation());
	LowerArm.SetRotation(FQuat::Slerp(FQuat::Identity, Twist, static_cast<double>(Reached)) * LowerArm.GetRotation());

	const auto Parent = Component.GetComponentSpaceTransform(Container.GetParentBoneIndex(Upper));
	InOutPose[Upper].SetRotation(UpperArm.GetRelativeTransform(Parent).GetRotation());
	InOutPose[Lower].SetRotation(LowerArm.GetRelativeTransform(UpperArm).GetRotation());
	InOutPose[Hand].SetRotation(End.GetRelativeTransform(LowerArm).GetRotation());
	return Reached;
}

