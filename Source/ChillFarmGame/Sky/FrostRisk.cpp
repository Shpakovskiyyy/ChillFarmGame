#include "FrostRisk.h"

namespace FrostRisk
{
	// No frost risk at or above this temperature, certain frost risk at or below the hard one.
	constexpr float FrostFreeTemperature = 4.f;
	constexpr float HardFrostTemperature = -2.f;
	constexpr float CloudCoverFactor = 0.5f;

	float Chance(float InTemperature, bool bClearSky)
	{
		const float Temperature = FMath::Clamp(InTemperature, HardFrostTemperature, FrostFreeTemperature);
		const float Range = FrostFreeTemperature - HardFrostTemperature;
		float Result = (FrostFreeTemperature - Temperature) / Range;
		if (!bClearSky) Result *= CloudCoverFactor;
		return Result;
	}
}
