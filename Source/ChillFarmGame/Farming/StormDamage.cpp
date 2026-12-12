#include "StormDamage.h"

namespace StormDamage
{
	int32 GetChancePercent(EWeatherType InWeather, bool bInProtected)
	{
		if (InWeather == EWeatherType::Storm && !bInProtected) return StormChancePercent;
		return 0;
	}

	bool IsHit(int32 InSeed, int32 InDay, const FIntPoint& InTile, int32 InChancePercent)
	{
		// Two different large odd multipliers, so swapping the coordinates changes the salt.
		const uint32 Salt = static_cast<uint32>(InTile.X) * 73856093u ^ static_cast<uint32>(InTile.Y) * 19349663u;
		const float Threshold = static_cast<float>(FMath::Clamp(InChancePercent, 0, 100)) / 100.f;
		return WeatherRules::Roll01(InSeed, InDay, Salt) < Threshold;
	}
}
