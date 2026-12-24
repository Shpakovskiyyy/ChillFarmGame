#include "TemperatureText.h"

namespace TemperatureText
{
	FString Format(float InCelsius)
	{
		const int32 Degrees = FMath::RoundToFloat(InCelsius);
		// -0.0 rounds away from a minus sign: anything below half a degree reads as plain "0".
		return FString::Printf(TEXT("%d \u00B0C"), Degrees == 0 ? 0 : Degrees);
	}
}
