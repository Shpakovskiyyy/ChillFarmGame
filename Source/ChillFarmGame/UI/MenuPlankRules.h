#pragma once

#include "CoreMinimal.h"

// How the planks of the 3D main menu signpost move. Pure rules, so they can be tested without a level.
//
// The planks hang as a ladder: the top one from the beam, each next one from the plank above. A plank
// that moves therefore carries the planks below it along.
namespace MenuPlankRules
{
	enum class EPlankState : uint8
	{
		Normal,
		Hover,
		Pressed,
		Disabled,
	};

	// How far a plank is from its rest pose. Roll is the tilt in degrees, positive tilts the right end down.
	// Push is the move towards the post in centimetres, negative swings the plank out. Drop is the move
	// down in centimetres.
	struct FPlankPose
	{
		float Roll = 0.f;
		float Push = 0.f;
		float Drop = 0.f;

		bool operator==(const FPlankPose& Other) const = default;
	};

	// Hover tilts and swings the plank out, a press pushes it in and lowers it a little.
	constexpr float HoverRoll = 4.f;
	constexpr float HoverPush = -3.f;
	constexpr float PressedPush = 6.f;
	constexpr float PressedDrop = 4.f;

	// How much of the motion of the plank above reaches the plank below. A roll or push is damped by the
	// rope, a drop is passed on in full because the ropes have a fixed length.
	constexpr float RollCarry = 0.5f;
	constexpr float PushCarry = 0.5f;
	constexpr float DropCarry = 1.f;

	// How fast a pose follows its target, per second.
	constexpr float FollowRate = 14.f;

	// Disabled wins over everything; a press counts only while the cursor is still on the plank.
	CHILLFARMGAME_API EPlankState GetState(bool bInEnabled, bool bInHovered, bool bInPressed);

	CHILLFARMGAME_API FPlankPose GetTargetPose(EPlankState InState);

	// Moves InCurrent towards InTarget. The same time passed in one step or in many steps gives the same
	// pose, and the target is never overshot. A step of zero or less changes nothing.
	CHILLFARMGAME_API FPlankPose Approach(const FPlankPose& InCurrent, const FPlankPose& InTarget, float InDeltaSeconds);

	// The pose each plank really has, top to bottom: its own pose plus the carried part of the plank above's
	// final pose.
	CHILLFARMGAME_API TArray<FPlankPose> GetLadderPoses(TConstArrayView<FPlankPose> InOwn);

	// A click counts when the mouse button went down and up on the same enabled plank.
	CHILLFARMGAME_API bool ShouldActivate(int32 InPressedIndex, int32 InReleasedIndex, bool bInEnabled);
}
