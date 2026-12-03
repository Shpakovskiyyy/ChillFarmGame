#include "PlayerMoveRules.h"

namespace PlayerMoveRules
{
	FMoveCommand FMoveMachine::OnKeys(const FVector2D& InKeys)
	{
		FMoveCommand Command;
		if (!InKeys.IsNearlyZero())
		{
			// Keys always win: a path or a cursor follow stops, the farmer walks where the keys say.
			Command.bStopPath = Mode == EMoveMode::Path;
			Mode = EMoveMode::Direct;
		}
		else if (Mode == EMoveMode::Direct)
		{
			// Released: the character's braking stops it.
			Mode = EMoveMode::Idle;
		}
		return Command;
	}

	FMoveCommand FMoveMachine::OnClickStarted()
	{
		bClickSwallowed = Mode == EMoveMode::Direct;
		return {};
	}

	FMoveCommand FMoveMachine::OnClickHeld(float InHeldSeconds)
	{
		FMoveCommand Command;
		if (bClickSwallowed || Mode == EMoveMode::Direct || IsShortPress(InHeldSeconds)) return Command;

		Command.bStopPath = Mode == EMoveMode::Path;
		Mode = EMoveMode::FollowCursor;
		return Command;
	}

	FMoveCommand FMoveMachine::OnClickReleased(float InHeldSeconds)
	{
		FMoveCommand Command;
		const bool bSwallowed = bClickSwallowed;
		bClickSwallowed = false;
		if (bSwallowed || Mode == EMoveMode::Direct) return Command;

		if (IsShortPress(InHeldSeconds))
		{
			// A new path replaces the old one; the path follower does that itself.
			Command.bStartPath = true;
			Mode = EMoveMode::Path;
		}
		else if (Mode == EMoveMode::FollowCursor)
		{
			Mode = EMoveMode::Idle;
		}
		return Command;
	}

	FMoveCommand FMoveMachine::OnClickCancelled()
	{
		bClickSwallowed = false;
		if (Mode == EMoveMode::FollowCursor) Mode = EMoveMode::Idle;
		return {};
	}

	void FMoveMachine::OnPathEnded()
	{
		if (Mode == EMoveMode::Path) Mode = EMoveMode::Idle;
	}

	FVector KeysToWorld(const FVector2D& InKeys, float InCameraYawDegrees)
	{
		const FVector2D Keys = InKeys.SizeSquared() > 1.0 ? InKeys.GetSafeNormal() : InKeys;
		double Sin = 0.0;
		double Cos = 1.0;
		FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(static_cast<double>(InCameraYawDegrees)));
		// The camera's forward on the ground is (Cos, Sin); its right is forward turned 90 degrees.
		const FVector Forward(Cos, Sin, 0.0);
		const FVector Right(-Sin, Cos, 0.0);
		return Forward * Keys.Y + Right * Keys.X;
	}
}
