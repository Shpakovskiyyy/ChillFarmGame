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

FPlankPose MenuPlankRules::GetKick(EPlankState InFrom, EPlankState InTo, const FKickRandom& InRandom)
{
	const auto Scale = 1.f + KickSpread * InRandom.Strength;

	if (InTo == EPlankState::Pressed && InFrom != EPlankState::Pressed)
	{
		return { PressKickTwist * InRandom.Twist, PressKickPush * Scale, 0.f };
	}
	if (InTo == EPlankState::Hover && InFrom == EPlankState::Normal)
	{
		const auto Direction = InRandom.Reverse < ReverseKickChance ? -1.f : 1.f;
		return { HoverKickRoll * Scale * Direction, HoverKickPush * Scale, 0.f };
	}
	return {};
}

FPlankSpring MenuPlankRules::Swing(const FPlankSpring& InSpring, const FPlankPose& InTarget, float InDeltaSeconds,
	float InDamping)
{
	if (InDeltaSeconds <= 0.f) return InSpring;

	// The exact solution of an underdamped spring, so the frame rate does not change the motion and a long
	// frame cannot make it blow up.
	const auto Decay = InDamping * SwingRate;
	const auto Frequency = SwingRate * FMath::Sqrt(1.f - FMath::Square(InDamping));
	const auto Fade = FMath::Exp(-Decay * InDeltaSeconds);
	const auto Cos = FMath::Cos(Frequency * InDeltaSeconds);
	const auto Sin = FMath::Sin(Frequency * InDeltaSeconds);

	FPlankSpring Result;
	const auto SwingAxis = [&](float FPlankPose::* Axis)
	{
		const auto Offset = InSpring.Pose.*Axis - InTarget.*Axis;
		const auto Speed = InSpring.Velocity.*Axis;
		Result.Pose.*Axis = InTarget.*Axis + Fade * (Offset * Cos + (Speed + Decay * Offset) / Frequency * Sin);
		Result.Velocity.*Axis = Fade * (Speed * Cos - (Decay * Speed + FMath::Square(SwingRate) * Offset) / Frequency * Sin);
	};
	SwingAxis(&FPlankPose::Roll);
	SwingAxis(&FPlankPose::Push);
	SwingAxis(&FPlankPose::Drop);
	return Result;
}

TArray<FPlankPose> MenuPlankRules::StepLadder(TConstArrayView<FPlankPose> InOwn, TArray<FPlankSpring>& InOutCarried,
	float InDeltaSeconds)
{
	InOutCarried.SetNum(InOwn.Num());

	TArray<FPlankPose> Result;
	Result.Reserve(InOwn.Num());
	for (auto i = 0; i < InOwn.Num(); ++i)
	{
		FPlankPose Pose = InOwn[i];
		if (i > 0)
		{
			const FPlankPose& Above = Result.Last();
			const FPlankPose Target{ RollCarry * Above.Roll, PushCarry * Above.Push, 0.f };
			InOutCarried[i] = Swing(InOutCarried[i], Target, InDeltaSeconds, CarriedDamping);
			Pose.Roll += InOutCarried[i].Pose.Roll;
			Pose.Push += InOutCarried[i].Pose.Push;
			Pose.Drop += DropCarry * Above.Drop;
		}
		Result.Add(Pose);
	}
	return Result;
}

FPlankLook MenuPlankRules::GetTargetLook(EPlankState InState)
{
	switch (InState)
	{
	case EPlankState::Hover: return { HoverTint, 0.f, HoverGlow, 0.f, 0.f };
	case EPlankState::Pressed: return { PressedTint, 0.f, 0.f, PressedPitch };
	case EPlankState::Disabled: return { DisabledTint, DisabledGrey, 0.f, 0.f };
	default: return {};
	}
}

FPlankLook MenuPlankRules::FadeLook(const FPlankLook& InLook, const FPlankLook& InTarget, float InDeltaSeconds)
{
	if (InDeltaSeconds <= 0.f) return InLook;

	const auto Share = 1.f - FMath::Exp(-LookRate * InDeltaSeconds);
	return {
		FMath::Lerp(InLook.Tint, InTarget.Tint, Share),
		FMath::Lerp(InLook.Grey, InTarget.Grey, Share),
		FMath::Lerp(InLook.Glow, InTarget.Glow, Share),
		FMath::Lerp(InLook.Pitch, InTarget.Pitch, Share),
	};
}

EPlankSound MenuPlankRules::GetSound(EPlankState InFrom, EPlankState InTo, bool bInPressedOnIt,
	float InSecondsSinceCreak)
{
	if (bInPressedOnIt) return InTo == EPlankState::Disabled ? EPlankSound::Thud : EPlankSound::Knock;

	const auto bArrived = InFrom == EPlankState::Normal && InTo == EPlankState::Hover;
	return bArrived && InSecondsSinceCreak >= CreakInterval ? EPlankSound::Creak : EPlankSound::None;
}

float MenuPlankRules::GetSoundPitch(float InRandom)
{
	return 1.f + SoundPitchSpread * InRandom;
}

bool MenuPlankRules::ShouldActivate(int32 InPressedIndex, int32 InReleasedIndex, bool bInEnabled)
{
	return bInEnabled && InPressedIndex != INDEX_NONE && InPressedIndex == InReleasedIndex;
}
