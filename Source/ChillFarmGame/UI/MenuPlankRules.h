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

	// The look of a plank and of the ropes that hang it.
	struct FPlankLook
	{
		// Multiplies the painted colours: above 1 is lit, below 1 is in shade.
		FLinearColor Tint = FLinearColor::White;

		// 0 to 1: how far the colours are washed to grey.
		float Grey = 0.f;

		// Light of its own, as a share of the colour, so it shows in shade and at night.
		float Glow = 0.f;

		// Degrees the bottom edge is pushed back, around the top edge.
		float Pitch = 0.f;

		// How far the middle of a rope bows out, in centimetres.
		float Slack = 0.f;

		bool operator==(const FPlankLook& Other) const = default;
	};

	// Hover is lit and warm, pressed is dark, tipped back and loose, disabled is grey on slack ropes.
	constexpr FLinearColor HoverTint(1.75f, 1.55f, 1.12f);
	constexpr FLinearColor PressedTint(0.56f, 0.5f, 0.47f);
	constexpr FLinearColor DisabledTint(0.82f, 0.82f, 0.84f);
	constexpr float HoverGlow = 0.22f;
	constexpr float PressedPitch = 14.f;
	constexpr float PressedSlack = 1.8f;
	constexpr float DisabledGrey = 0.88f;
	constexpr float DisabledSlack = 4.2f;

	// A rope never bows out by more than this share of its length, so a short one does not kink.
	constexpr float MaxSlackShare = 0.25f;

	// How quickly the look follows the state: the share of the way left shrinks by e every 1/LookRate seconds.
	constexpr float LookRate = 16.f;

	// A rope as a Hermite curve: the tangents at its two ends.
	struct FRopeTangents
	{
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
	};

	enum class EPlankSound : uint8
	{
		None,
		Creak,
		Knock,
		Thud,
	};

	// A creak is not repeated sooner than this, so a cursor sweeping over the planks does not rattle.
	constexpr float CreakInterval = 0.18f;

	// How far above or below its own pitch a sound can play.
	constexpr float SoundPitchSpread = 0.07f;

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

	CHILLFARMGAME_API FPlankLook GetTargetLook(EPlankState InState);

	// The look moved towards InTarget for the given time, the same in one step or in many.
	CHILLFARMGAME_API FPlankLook FadeLook(const FPlankLook& InLook, const FPlankLook& InTarget, float InDeltaSeconds);

	// The tangents of a rope from InFrom to InTo whose middle is InSlack along InSide off the straight line.
	// Without slack the rope is straight, and MaxSlackShare bounds the bow of a short one. The ends never move, so a rope stays tied in every pose.
	CHILLFARMGAME_API FRopeTangents GetRopeTangents(const FVector& InFrom, const FVector& InTo, const FVector& InSide,
		float InSlack);

	// What one plank is heard doing this frame. A press knocks, or thuds on a disabled plank; a cursor arriving
	// from rest creaks, unless a creak was heard less than CreakInterval ago.
	CHILLFARMGAME_API EPlankSound GetSound(EPlankState InFrom, EPlankState InTo, bool bInPressedOnIt,
		float InSecondsSinceCreak);

	// InRandom is -1 to 1.
	CHILLFARMGAME_API float GetSoundPitch(float InRandom);

	// A click counts when the mouse button went down and up on the same enabled plank.
	CHILLFARMGAME_API bool ShouldActivate(int32 InPressedIndex, int32 InReleasedIndex, bool bInEnabled);
}
