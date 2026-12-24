#pragma once

#include "CoreMinimal.h"
#include "Stamina.h"

// How much of a nap becomes stamina. A pure rule: something holds the current value and asks
// how much a nap would restore; the rule never touches the world or the player.
namespace Nap
{
	// Napping this long gives 1 stamina.
	inline constexpr int32 MinutesPerStamina = 3;

	// The most a single nap can restore.
	inline constexpr int32 MaxGain = 30;

	// How long the farmer naps: until more sleep would give nothing.
	inline constexpr int32 Minutes = MinutesPerStamina * MaxGain;

	// Stamina after napping InMinutes: 1 per full 3 minutes, at most MaxGain, never above
	// Stamina::Max. Negative minutes restore nothing.
	CHILLFARMGAME_API int32 Restore(int32 InStamina, int32 InMinutes);
}
