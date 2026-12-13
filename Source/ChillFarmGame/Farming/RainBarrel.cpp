#include "RainBarrel.h"

namespace RainBarrel
{
	int32 Collect(int32 InLevel, EWeatherType InWeather)
	{
		int32 Gained = 0;
		if (InWeather == EWeatherType::Rain) Gained = 40;
		else if (InWeather == EWeatherType::Storm) Gained = 80;
		return FMath::Min(InLevel + Gained, Capacity);
	}

	int32 Draw(int32& InOutLevel, int32 InWanted)
	{
		const auto Taken = FMath::Min(FMath::Max(InWanted, 0), FMath::Max(InOutLevel, 0));
		InOutLevel -= Taken;
		return Taken;
	}
}
