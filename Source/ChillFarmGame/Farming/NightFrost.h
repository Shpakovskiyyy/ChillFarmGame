#pragma once

#include "CoreMinimal.h"

#include "WeatherRules.h"

// Which nights freeze, and what the player is told about it.
//
// The roll follows from the world seed and the day, like the weather, so nothing is saved and tonight's
// frost can be told in the morning. The seasons are warm enough that only winter nights freeze. The farm
// is taken to lie in the valley: the height of a field does not matter.
namespace NightFrost
{
	// The day's temperature on the farm, in degrees Celsius.
	CHILLFARMGAME_API int32 GetDayTemperature(int32 InSeed, int32 InDay, EWeatherType InWeather);

	// The coldest the night after this day gets. 0 or below is frost (Temperature::IsKilledByFrost).
	// Never warmer than the day; a night the frost spares is as warm as the day.
	CHILLFARMGAME_API int32 GetNightTemperature(int32 InSeed, int32 InDay, EWeatherType InWeather);

	// How many mornings before winter the player is warned.
	inline constexpr int32 WarningDays = 3;

	// The morning summary's lines about frost. InKilled: crops last night's frost took. InTender: planted
	// crops that a frost would take. InDay: the day that starts.
	CHILLFARMGAME_API TArray<FText> GetNews(int32 InKilled, int32 InTender, bool bInFrostTonight, int32 InDay);
}
