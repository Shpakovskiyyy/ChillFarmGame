#pragma once

#include "CoreMinimal.h"

// How the farmer is being moved, and what one input does to that: a click paths on the navmesh,
// a held click follows the cursor, the movement keys walk directly and win over both. Pure logic,
// so the switching is tested without a world (PlayerMoveSpec); the controller carries it out.
namespace PlayerMoveRules
{
	enum class EMoveMode : uint8
	{
		Idle,
		Path,         // walking a navmesh path to a clicked point
		FollowCursor, // the click is held: walking straight towards the cursor
		Direct,       // the movement keys are down
	};

	// What the controller does once, on top of the continuous movement the mode implies.
	struct FMoveCommand
	{
		bool bStopPath = false;  // abort the path being followed
		bool bStartPath = false; // path to the clicked point

		bool operator==(const FMoveCommand& InOther) const = default;
	};

	class FMoveMachine
	{
	public:
		explicit FMoveMachine(float InShortPressSeconds = 0.3f) : ShortPressSeconds(InShortPressSeconds) {}

		EMoveMode GetMode() const { return Mode; }

		// The movement keys as they are this frame (zero when none is down).
		FMoveCommand OnKeys(const FVector2D& InKeys);

		// The move button went down. Nothing happens yet: a short press paths, a long one follows.
		FMoveCommand OnClickStarted();

		// The move button is still down, InHeldSeconds after it went down.
		FMoveCommand OnClickHeld(float InHeldSeconds);

		// The move button came up InHeldSeconds after it went down.
		FMoveCommand OnClickReleased(float InHeldSeconds);

		// The move button came up, but the click orders nothing (it ended over an open wheel, or never
		// found ground): a follow it started ends, a path already being walked goes on.
		FMoveCommand OnClickCancelled();

		// The path follower finished, failed or was aborted by something else.
		void OnPathEnded();

	private:
		bool IsShortPress(float InHeldSeconds) const { return InHeldSeconds <= ShortPressSeconds; }

		float ShortPressSeconds;
		EMoveMode Mode = EMoveMode::Idle;
		// The keys were down when the click started: the click is the keys', not a move order.
		bool bClickSwallowed = false;
	};

	// Turns the movement keys (X right, Y forward, as Enhanced Input gives WASD) into a direction on
	// the ground, relative to the camera's yaw in degrees. Diagonals are no faster than straight lines.
	FVector KeysToWorld(const FVector2D& InKeys, float InCameraYawDegrees);
}
