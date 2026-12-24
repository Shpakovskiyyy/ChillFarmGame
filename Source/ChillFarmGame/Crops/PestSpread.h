#pragma once

#include "CoreMinimal.h"
#include "WeatherRules.h"

// Which crop tiles catch pests overnight from infested neighbours of the same kind. Each night is decided by the
// world seed and the day number, but the infested set builds up over nights, so it is
// saved with the crops (FCropState::bPests). UCropSubsystem::PassPestNight runs it.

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

	// The chance, in percent, that pests come to a crop by themselves in a summer night.
	inline constexpr int32 StartChancePercent = 1;

	// Whether pests come to this tile by themselves in the night that ends this day. The same seed and day
	// always give the same answer.
	CHILLFARMGAME_API bool Starts(int32 InSeed, int32 InDay, const FIntPoint& InTile, int32 InChancePercent = StartChancePercent);
}
