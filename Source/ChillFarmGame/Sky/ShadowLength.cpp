#include "ShadowLength.h"

namespace ShadowLength
{
	float Multiplier(float InClockHour)
	{
		if (InClockHour < 6.f || InClockHour > 18.f) return 3.f;

		// The distance from noon, in hours, over the six hours from noon to the edge of the day.
		const float FromNoon = FMath::Abs(InClockHour - 12.f) / 6.f;
		return 0.5f + 2.5f * FromNoon;
	}
}
