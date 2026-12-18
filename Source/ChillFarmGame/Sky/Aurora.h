#pragma once

#include "CoreMinimal.h"

// How strong the aurora is at a given season and hour. Pure rule: it follows the season and the
// clock only, so it is never saved and returns the same value after a load.
namespace Aurora
{
	// The season number the aurora can be seen in.
	inline constexpr int32 FullStrengthSeason = 3;

	// The hours the aurora is strongest: from FullStrengthStartHour until FullStrengthEndHour,
	// both ends included. This crosses midnight.
	inline constexpr float FullStrengthStartHour = 22.f;
	inline constexpr float FullStrengthEndHour = 2.f;

	// The faint hours: from DimStartHour until FullStrengthStartHour, first end included.
	inline constexpr float DimStartHour = 20.f;

	// 1 in the full hours, 0.5 in the faint hours, 0 otherwise. Only in FullStrengthSeason with a
	// clear sky; every other season or a cloudy sky gives 0. Hour runs 0..24 on the clock.
	CHILLFARMGAME_API float Strength(int32 InSeason, float InHour, bool bClearSky);
}
