#pragma once

#include "CoreMinimal.h"

#include "WeatherRules.h"

// When a rainbow can be seen: the morning after a wet day. Like the weather, it is decided by the
// days alone, so nothing is saved and a load gives the same result.
namespace Rainbow
{
	// Whether a rainbow can be seen at an hour (0..24) of today: yesterday was Rain or Storm, today
	// is Clear, and the hour is from 6 up to but not including 11.
	CHILLFARMGAME_API bool IsVisible(EWeatherType InYesterday, EWeatherType InToday, float InHour);
}
