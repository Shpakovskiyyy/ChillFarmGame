#include "StarRules.h"

namespace StarRules
{
	float GetBrightness(float InHour, float InCloud01, float InMoonLit01)
	{
		// Night ramps from hour 19 to hour 20 and stays full after that.
		const float Night = FMath::Clamp(InHour - 19.f, 0.f, 1.f);
		const float Cloud = FMath::Clamp(InCloud01, 0.f, 1.f);
		const float Moon = FMath::Clamp(InMoonLit01, 0.f, 1.f);
		return Night * (1.f - Cloud) * (1.f - 0.5f * Moon);
	}
}
