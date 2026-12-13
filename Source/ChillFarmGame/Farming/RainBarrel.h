#pragma once

#include "CoreMinimal.h"

#include "WeatherRules.h"

// How much water a rain barrel holds. Pure rules over the level, no world state: whoever holds the
// barrel keeps the number.
namespace RainBarrel
{
	// The most water the barrel can hold.
	inline constexpr int32 Capacity = 200;

	// The water a day's weather adds, never above Capacity: 40 on Rain, 80 on Storm, none otherwise.
	CHILLFARMGAME_API int32 Collect(int32 InLevel, EWeatherType InWeather);

	// Takes up to InWanted from InOutLevel and returns what it took. A negative InWanted takes 0.
	CHILLFARMGAME_API int32 Draw(int32& InOutLevel, int32 InWanted);
}
