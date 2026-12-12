#include "Temperature.h"


namespace TemperaturePrivate
{
	// One salt for the day's temperature roll, apart from the weather's so the two never move together.
	constexpr uint32 VariationSalt = 0x71E3u;

	// The season's base temperature, in degrees, on a clear day at height level 0.
	int32 GetSeasonBase(EFarmSeason InSeason)
	{
		switch (InSeason)
		{
			case EFarmSeason::Spring: return 12;
			case EFarmSeason::Summer: return 24;
			case EFarmSeason::Autumn: return 11;
			case EFarmSeason::Winter: return -2;
			default: return 0;
		}
	}

	// How much each weather moves the temperature away from the season's base, in degrees.
	int32 GetWeatherOffset(EWeatherType InType)
	{
		switch (InType)
		{
			case EWeatherType::Clear: return 2;
			case EWeatherType::Cloudy: return 0;
			case EWeatherType::Rain: return -2;
			case EWeatherType::Storm: return -3;
			case EWeatherType::Snow: return -3;
			default: return 0;
		}
	}
}


int32 Temperature::GetDayVariation(int32 InSeed, int32 InDay)
{
	// Seven outcomes, about as likely as each other: -3, -2, ... 0, ... 2, 3.
	return FMath::FloorToInt(WeatherRules::Roll01(InSeed, InDay, TemperaturePrivate::VariationSalt) * (MaxVariation * 2 + 1)) - MaxVariation;
}

int32 Temperature::GetTemperature(EFarmSeason InSeason, EWeatherType InWeather, int32 InHeightLevel, int32 InVariation)
{
	// One degree colder per height level; height levels below the valley floor are just the floor.
	const int32 Height = FMath::Max(0, InHeightLevel);
	const int32 Variation = FMath::Clamp(InVariation, -MaxVariation, MaxVariation);
	return TemperaturePrivate::GetSeasonBase(InSeason) + TemperaturePrivate::GetWeatherOffset(InWeather) - Height + Variation;
}

float Temperature::GetGrowthFactor(int32 InTemperature, const FCropTemperatureRange& InRange)
{
	// How far the temperature sits outside the range: 0 when it is inside, in degrees past the end
	// when it is outside.
	const int32 Outside = FMath::Max(0, InRange.Min - InTemperature) + FMath::Max(0, InTemperature - InRange.Max);
	// Past the falloff the crop does not grow at all.
	return FMath::Clamp(1.f - static_cast<float>(Outside) / static_cast<float>(GrowthFalloffDegrees), 0.f, 1.f);
}

bool Temperature::IsKilledByFrost(int32 InTemperature, bool bInHardy)
{
	// Frost freezes the water in a tender crop; a hardy one shrugs it off.
	return !bInHardy && InTemperature <= 0;
}
