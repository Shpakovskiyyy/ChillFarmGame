#pragma once

#include "CoreMinimal.h"

// How much cloth the loom weaves. A pure rule: it takes numbers and returns a number, and never
// touches the world.
namespace Loom
{
	// Hours to weave one piece of cloth, one at a time.
	inline constexpr int32 HoursPerCloth = 4;

	// How many pieces are finished from wool loaded and hours woven: the hours weave one piece
	// each, at most as many as the wool loaded. Negative input counts as 0.
	CHILLFARMGAME_API int32 Ready(int32 InWool, int32 InHours);
}
