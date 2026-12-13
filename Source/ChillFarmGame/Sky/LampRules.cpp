#include "LampRules.h"

namespace LampRules
{
	float GetBrightness(float InHour)
	{
		// Dawn fade 7 - hour, dark through the day, then the dusk fade hour - 18.
		if (InHour < 7.f) return FMath::Clamp(7.f - InHour, 0.f, 1.f);
		if (InHour >= 19.f) return 1.f;
		return FMath::Clamp(InHour - 18.f, 0.f, 1.f);
	}
}
