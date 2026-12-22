#pragma once

#include "CoreMinimal.h"


enum class EFishingPhase : uint8
{
	// No line in the water.
	Idle,
	Waiting,
	// A fish is on the hook for FFishingCast::BiteSeconds.
	Bite,
};


// What pressing the button did to a cast.
enum class EFishingPress : uint8
{
	Nothing,
	PulledIn,
	Caught,
};


// One cast of the rod, from the float landing until the line comes in. Plain: the caller brings the time, the
// bite chance (Fishing::GetBiteChancePercent) and the rolls.
struct CHILLFARMGAME_API FFishingCast
{
	// How often the chance is rolled, and how long a bite waits for the button.
	static inline constexpr float CheckSeconds = 2.f;
	static inline constexpr float BiteSeconds = 1.25f;

	EFishingPhase Phase = EFishingPhase::Idle;

	// In this phase, since it began or since the last roll.
	float Seconds = 0.f;

	void Start();

	// Lets time pass, with the chance in percent and a roll in 0..1 that is used if a check comes up. A bite
	// nobody answers goes back to waiting. At most one change per call, so steps should be short. Returns
	// whether a bite began.
	bool Advance(float InSeconds, int32 InChancePercent, float InRoll01);

	// The button: lands a fish that bites, otherwise pulls the line in. The cast is over either way.
	EFishingPress Press();
};


// Which fish bites and how long it is.
namespace FishPicker
{
	// The index a roll (0..1) lands on, in proportion to the weights; negative weights count as 0. INDEX_NONE
	// when nothing has any weight.
	CHILLFARMGAME_API int32 Pick(TConstArrayView<int32> InWeights, float InRoll01);

	// The length in centimetres (FishSize) with the roll squared, so most fish are small and trophies are rare.
	CHILLFARMGAME_API int32 GetSize(int32 InMinCm, int32 InMaxCm, float InRoll01);
}
