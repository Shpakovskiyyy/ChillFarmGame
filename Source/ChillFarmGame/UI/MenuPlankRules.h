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

	// A plank swings on a damped spring: how fast it swings, in radians per second, and how quickly the swing
	// dies out (1 would not swing at all). The motion carried from the plank above is damped more, so it
	// stays weaker than what causes it.
	constexpr float SwingRate = 14.f;
	constexpr float SwingDamping = 0.35f;
	constexpr float CarriedDamping = 0.6f;

	// The speed a plank is kicked off with when the cursor arrives or presses, per second.
	constexpr float HoverKickRoll = 40.f;
	constexpr float HoverKickPush = -25.f;
	constexpr float PressKickTwist = 45.f;
	constexpr float PressKickPush = 20.f;

	// How far a kick can be stronger or weaker than usual, and how often a hover kick tips the other way.
	constexpr float KickSpread = 0.3f;
	constexpr float ReverseKickChance = 0.2f;

	// A pose and how fast it is changing, per second.
	struct FPlankSpring
	{
		FPlankPose Pose;
		FPlankPose Velocity;
	};

	// The random numbers of one kick.
	struct FKickRandom
	{
		// -1 to 1: weaker or stronger than usual.
		float Strength = 0.f;

		// -1 to 1: which end a press pushes down, and how far.
		float Twist = 0.f;

		// 0 to 1: a hover kick below ReverseKickChance tips the other way first.
		float Reverse = 1.f;
	};

	// Disabled wins over everything; a press counts only while the cursor is still on the plank.
	CHILLFARMGAME_API EPlankState GetState(bool bInEnabled, bool bInHovered, bool bInPressed);

	CHILLFARMGAME_API FPlankPose GetTargetPose(EPlankState InState);

	// The velocity a plank is given when its state changes. Only a cursor arriving from rest and a press kick,
	// every other change gives none.
	CHILLFARMGAME_API FPlankPose GetKick(EPlankState InFrom, EPlankState InTo, const FKickRandom& InRandom);

	// The spring swung towards InTarget for the given time. The same time passed in one step or in many steps
	// gives the same result. A step of zero or less changes nothing.
	CHILLFARMGAME_API FPlankSpring Swing(const FPlankSpring& InSpring, const FPlankPose& InTarget, float InDeltaSeconds,
		float InDamping = SwingDamping);

	// The pose each plank really has, top to bottom: its own pose plus the carried part of the plank above's
	// final pose. The carried roll and push swing after the plank above, a bit late; InOutCarried keeps that
	// motion, one spring per plank. The drop is passed on at once, the ropes do not stretch.
	CHILLFARMGAME_API TArray<FPlankPose> StepLadder(TConstArrayView<FPlankPose> InOwn, TArray<FPlankSpring>& InOutCarried,
		float InDeltaSeconds);

	// A click counts when the mouse button went down and up on the same enabled plank.
	CHILLFARMGAME_API bool ShouldActivate(int32 InPressedIndex, int32 InReleasedIndex, bool bInEnabled);
}
