#include "ChimneySmoke.h"

namespace ChimneySmoke
{
	float Amount(float InTemperature, bool bHome)
	{
		if (!bHome) return 0.f;

		const auto Clamped = FMath::Clamp(InTemperature, 0.f, ColdDegrees);
		return FMath::Lerp(WarmAmount, 1.f, 1.f - Clamped / ColdDegrees);
	}
}
