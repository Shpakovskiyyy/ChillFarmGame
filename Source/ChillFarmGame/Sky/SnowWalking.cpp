#include "SnowWalking.h"

namespace SnowWalking
{
	float GetSpeedMultiplier(float InCover, bool bInOnRoad)
	{
		if (bInOnRoad) return 1.f;

		const float Cover = FMath::Clamp(InCover, 0.f, 1.f);
		// Full speed with no snow, falling linearly to MinSpeedMultiplier at DeepCover and
		// staying there.
		const float Ratio = FMath::Min(Cover / DeepCover, 1.f);
		return 1.f - (1.f - MinSpeedMultiplier) * Ratio;
	}
}
