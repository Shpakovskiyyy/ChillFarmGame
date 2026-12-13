#pragma once

#include "CoreMinimal.h"
#include "WeatherRules.h"

// Which crop tiles catch pests overnight from infested neighbours of the same kind. Each night is decided by the
// world seed and the day number, but the infested set builds up over nights, so whoever wires this up
// has to save it.

namespace PestSpread
{
	// The chance percent a candidate tile has of catching pests in one night.
	inline constexpr int32 SpreadChancePercent = 25;

	// The infested set after one night. Old infested tiles stay unless their crop is gone from the
	// map; an orthogonally neighbouring tile with the same crop name catches pests with chance
	// InChancePercent, clamped to 0..100. One step per night: tiles infected tonight do not spread
	// tonight. Each candidate rolls once from a salt of its position, so the result does not depend
	// on TMap order.
	CHILLFARMGAME_API TSet<FIntPoint> Spread(const TMap<FIntPoint, FName>& InCrops, const TSet<FIntPoint>& InInfested, int32 InSeed, int32 InDay, int32 InChancePercent);
}
