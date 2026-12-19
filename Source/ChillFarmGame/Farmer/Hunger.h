#pragma once

#include "CoreMinimal.h"

// The farmer's hunger: a plain rule, no state of its own. Something holds the current value and
// calls these; the rules never touch the world or the player.
namespace Hunger
{
	// A full hunger bar: at Max the farmer cannot eat more.
	inline constexpr int32 Max = 100;

	// How much hunger rises per hour of work.
	inline constexpr int32 PerHour = 4;

	// Hunger of StarveAt and above counts as starving.
	inline constexpr int32 StarveAt = 80;

	// The hunger after InHours hours of work. Negative hours count as 0; the result is 0..Max.
	CHILLFARMGAME_API int32 After(int32 InHunger, int32 InHours);

	// The hunger after eating InFood. Negative hunger or food counts as 0; the result is 0..Max.
	CHILLFARMGAME_API int32 Eat(int32 InHunger, int32 InFood);

	// Whether hunger is at the starving mark.
	CHILLFARMGAME_API bool IsStarving(int32 InHunger);
}
