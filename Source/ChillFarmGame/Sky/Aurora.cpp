#include "Aurora.h"

namespace Aurora
{
	float Strength(int32 InSeason, float InHour, bool bClearSky)
	{
		if (InSeason != FullStrengthSeason || !bClearSky) return 0.f;
		if (InHour >= FullStrengthStartHour || InHour <= FullStrengthEndHour) return 1.f;
		if (InHour >= DimStartHour) return 0.5f;
		return 0.f;
	}
}
