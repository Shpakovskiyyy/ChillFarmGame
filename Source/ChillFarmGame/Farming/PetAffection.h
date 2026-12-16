#pragma once

#include "CoreMinimal.h"

// How a pet's affection level changes. A pure rule: it takes a level and returns a level, and never
// touches the world. The level is the pet's bond with the farmer, clamped to 0..MaxLevel.
namespace PetAffection
{
	// The affection level lives in 0..MaxLevel.
	inline constexpr int32 MinLevel = 0;
	inline constexpr int32 MaxLevel = 100;

	// How many levels petting adds.
	inline constexpr int32 PetGain = 5;

	// Days since the pet was last petted that cost nothing.
	inline constexpr int32 NeglectFreeDays = 2;

	// Levels lost per day of neglect beyond the free days.
	inline constexpr int32 NeglectLossPerDay = 3;

	// Petting raises the level by PetGain, capped at MaxLevel. A level above the range is clamped.
	CHILLFARMGAME_API int32 Pet(int32 InLevel);

	// Neglect costs nothing for 0 to NeglectFreeDays days. Each day beyond that costs
	// NeglectLossPerDay levels, never below MinLevel. Negative days count as 0. A level above the
	// range is clamped.
	CHILLFARMGAME_API int32 Neglect(int32 InLevel, int32 InDaysSincePetted);
}
