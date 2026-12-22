#include "FishingCast.h"

#include "FishSize.h"


void FFishingCast::Start()
{
	Phase = EFishingPhase::Waiting;
	Seconds = 0.f;
}

bool FFishingCast::Advance(float InSeconds, int32 InChancePercent, float InRoll01)
{
	if (Phase == EFishingPhase::Idle) return false;
	Seconds += FMath::Max(0.f, InSeconds);

	if (Phase == EFishingPhase::Bite)
	{
		if (Seconds < BiteSeconds) return false;
		Phase = EFishingPhase::Waiting;
		Seconds -= BiteSeconds;
		return false;
	}

	if (Seconds < CheckSeconds) return false;
	Seconds -= CheckSeconds;
	if (InRoll01 * 100.f >= InChancePercent) return false;

	Phase = EFishingPhase::Bite;
	Seconds = 0.f;
	return true;
}

EFishingPress FFishingCast::Press()
{
	const auto Before = Phase;
	Phase = EFishingPhase::Idle;
	Seconds = 0.f;
	if (Before == EFishingPhase::Idle) return EFishingPress::Nothing;
	return Before == EFishingPhase::Bite ? EFishingPress::Caught : EFishingPress::PulledIn;
}


namespace FishPicker
{
	int32 Pick(TConstArrayView<int32> InWeights, float InRoll01)
	{
		int32 Total = 0;
		for (const int32 Weight : InWeights) Total += FMath::Max(0, Weight);
		if (Total <= 0) return INDEX_NONE;

		// Below Total also for a roll of 1.
		int32 Left = FMath::Clamp(FMath::FloorToInt32(InRoll01 * Total), 0, Total - 1);
		for (int32 Index = 0; Index < InWeights.Num(); ++Index)
		{
			Left -= FMath::Max(0, InWeights[Index]);
			if (Left < 0) return Index;
		}
		return INDEX_NONE;
	}

	int32 GetSize(int32 InMinCm, int32 InMaxCm, float InRoll01)
	{
		const auto Roll = FMath::Clamp(InRoll01, 0.f, 1.f);
		return FishSize::Centimetres(InMinCm, InMaxCm, Roll * Roll);
	}
}
