#include "MorningFog.h"

namespace MorningFog
{
	float GetStrength(float InClockHour, bool bInRainedYesterday, EFarmSeason InSeason)
	{
		float Peak = BasePeak;
		if (bInRainedYesterday) Peak += RainBonus;
		if (InSeason == EFarmSeason::Autumn) Peak += AutumnBonus;
		if (InSeason == EFarmSeason::Summer) Peak -= SummerPenalty;

		// Full peak until 7:00, then a straight line down to 0 at 10:00, then nothing.
		const float Fade = FMath::Clamp((GoneHour - InClockHour) / (GoneHour - PeakUntilHour), 0.f, 1.f);

		return FMath::Clamp(Peak, 0.f, 1.f) * Fade;
	}
}
