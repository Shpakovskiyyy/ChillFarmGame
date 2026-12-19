#include "MenuPlankRules.h"

using namespace MenuPlankRules;

EPlankState MenuPlankRules::GetState(bool bInEnabled, bool bInHovered, bool bInPressed)
{
	if (!bInEnabled) return EPlankState::Disabled;
	if (!bInHovered) return EPlankState::Normal;
	return bInPressed ? EPlankState::Pressed : EPlankState::Hover;
}

FPlankPose MenuPlankRules::GetTargetPose(EPlankState InState)
{
	switch (InState)
	{
	case EPlankState::Hover: return { HoverRoll, HoverPush, 0.f };
	case EPlankState::Pressed: return { 0.f, PressedPush, PressedDrop };
	default: return {};
	}
}

FPlankPose MenuPlankRules::Approach(const FPlankPose& InCurrent, const FPlankPose& InTarget, float InDeltaSeconds)
{
	if (InDeltaSeconds <= 0.f) return InCurrent;

	// Exponential follow: a rate, not a fixed fraction, so the frame rate does not change the motion.
	const auto Alpha = 1.f - FMath::Exp(-FollowRate * InDeltaSeconds);
	return {
		FMath::Lerp(InCurrent.Roll, InTarget.Roll, Alpha),
		FMath::Lerp(InCurrent.Push, InTarget.Push, Alpha),
		FMath::Lerp(InCurrent.Drop, InTarget.Drop, Alpha),
	};
}

TArray<FPlankPose> MenuPlankRules::GetLadderPoses(TConstArrayView<FPlankPose> InOwn)
{
	TArray<FPlankPose> Result;
	Result.Reserve(InOwn.Num());
	for (const FPlankPose& Own : InOwn)
	{
		FPlankPose Pose = Own;
		if (!Result.IsEmpty())
		{
			const FPlankPose& Above = Result.Last();
			Pose.Roll += RollCarry * Above.Roll;
			Pose.Push += PushCarry * Above.Push;
			Pose.Drop += DropCarry * Above.Drop;
		}
		Result.Add(Pose);
	}
	return Result;
}

bool MenuPlankRules::ShouldActivate(int32 InPressedIndex, int32 InReleasedIndex, bool bInEnabled)
{
	return bInEnabled && InPressedIndex != INDEX_NONE && InPressedIndex == InReleasedIndex;
}
