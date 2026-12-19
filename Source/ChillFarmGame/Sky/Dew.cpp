#include "Dew.h"

namespace Dew
{
	namespace
	{
		// The tunables of the dew curve, in one place.
		constexpr float PeakStrength = 0.6f;
		constexpr float RainedBonus = 0.4f;
		constexpr float FullFromHour = 5.f;
		constexpr float FullToHour = 8.f;
		constexpr float FadeEndHour = 9.f;
	}

	float Strength(float InClockHour, bool bInRained)
	{
		if (InClockHour < FullFromHour || InClockHour >= FadeEndHour) return 0.f;

		// 1 through the full hours, a straight line down to 0 across the fade hour.
		float Fade = 1.f;
		if (InClockHour > FullToHour)
		{
			Fade = (FadeEndHour - InClockHour) / (FadeEndHour - FullToHour);
		}

		const float Peak = PeakStrength + (bInRained ? RainedBonus : 0.f);
		return Peak * Fade;
	}
}
