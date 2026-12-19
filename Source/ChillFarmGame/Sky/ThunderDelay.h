#pragma once

#include "CoreMinimal.h"

// How long thunder takes to reach the player after a strike is seen. A pure rule: nothing in the
// game uses it yet.
namespace ThunderDelay
{
	// Tunables, read by every function here.
	inline constexpr float SpeedOfSoundMetresPerSecond = 343.f;
	inline constexpr float CloseMetres = 1000.f;

	// Seconds sound takes to travel the distance; negative metres count as 0.
	CHILLFARMGAME_API float Seconds(float InMetres);

	// Whether a strike is close enough to hear thunder at once: under CloseMetres.
	CHILLFARMGAME_API bool IsClose(float InMetres);
}
