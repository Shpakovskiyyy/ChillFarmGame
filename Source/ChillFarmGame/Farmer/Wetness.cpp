#include "Wetness.h"

namespace Wetness
{
	float After(float InWetness, float InSeconds, bool bRain)
	{
		const float Seconds = FMath::Max(InSeconds, 0.f);
		const float Rate = bRain ? RainRate : -DryRate;
		return FMath::Clamp(InWetness + Rate * Seconds, 0.f, 1.f);
	}
}
