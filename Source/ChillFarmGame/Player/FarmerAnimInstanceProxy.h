#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"


// One finger bone's rotation in the grip pose.
struct FFarmerGripBone
{
	FName Bone;
	FQuat Rotation = FQuat::Identity;
	bool bLeftHand = false;
};


// The arm carrying a hand.
struct FFarmerArmBone
{
	// The upper arm.
	FName Bone;
	FName LowerBone;
	FName HandBone;
	// In the upper arm's parent space; a positive turn about it takes the arm away from the body.
	FVector OutAxis = FVector::ZeroVector;
	// The body mesh's tool socket in the hand bone's space; unset when the mesh has none.
	TOptional<FTransform> Socket;
};


// How far each hand is closed, and its arm held out in degrees (index by EFarmerHand).
struct FFarmerGripState
{
	float Weight[2] = { 0.f, 0.f };
	float ArmOut[2] = { 0.f, 0.f };
	float Carry[2] = { 0.f, 0.f };
	// How far the free hand is brought onto the shaft of a two-handed swing, and the hand that leads.
	float Reach = 0.f;
	int32 MainHand = 0;
};


// Closes the fingers over whatever the anim graph made, actions included, so no AnimBP needs a node for it (D88).
struct FFarmerAnimInstanceProxy : public FAnimInstanceProxy
{
	explicit FFarmerAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	void ApplyGrip(FCompactPose& InOutPose) const;
	// Turns the holding arm towards the steady hold of a carried thing, by InWeight.
	void CarryArm(FCompactPose& InOutPose, int32 InHand, float InWeight) const;
	// Bends the free arm so its hand holds the shaft. Returns how far it got there, 0 when out of reach.
	float ReachForShaft(FCompactPose& InOutPose) const;

private:
	TArray<FFarmerGripBone> Bones;
	FFarmerArmBone Arms[2];
	FFarmerGripState Grip;
	int32 Revision = 0;
};
