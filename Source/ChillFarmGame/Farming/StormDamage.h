#pragma once

#include "CoreMinimal.h"
#include "WeatherRules.h"

// Which crop tiles a storm night hits. Like the weather, it is decided by the world seed and the day
// number only, so nothing is saved and a load gives the same result.
namespace StormDamage
{
	// The chance a crop tile is hit on a storm night, per cent, when nothing protects it.
	inline constexpr int32 StormChancePercent = 30;

	// The chance percent a tile has of being hit tonight: StormChancePercent for an unprotected
	// crop in a storm, none otherwise. (What protects a crop is decided later.)
	CHILLFARMGAME_API int32 GetChancePercent(EWeatherType InWeather, bool bInProtected);

	// Whether one tile is hit tonight: the salt comes from the tile, so (X, Y) and (Y, X) roll
	// different numbers, and the chance is clamped to 0..100.
	CHILLFARMGAME_API bool IsHit(int32 InSeed, int32 InDay, const FIntPoint& InTile, int32 InChancePercent);
}
