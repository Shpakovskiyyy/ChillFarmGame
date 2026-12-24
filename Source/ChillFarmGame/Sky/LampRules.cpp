#include "LampRules.h"

namespace LampRules
{
	// The hour the lamps start going out: before it they fade toward none through the morning.
	inline constexpr float DawnFadeHour = 7.f;

	// The hour the day's light ends: the lamps are coming on through the evening up to here.
	inline constexpr float DuskFadeStartHour = 18.f;

	// The hour the lamps are at full: at or after it they are fully on through the night.
	inline constexpr float FullNightHour = 19.f;

	float GetBrightness(float InHour)
	{
		// Dawn fade from DawnFadeHour, dark through the day, then the dusk fade up to FullNightHour.
		if (InHour < DawnFadeHour) return FMath::Clamp(DawnFadeHour - InHour, 0.f, 1.f);
		if (InHour >= FullNightHour) return 1.f;
		return FMath::Clamp(InHour - DuskFadeStartHour, 0.f, 1.f);
	}

	float GetBrightness(float InHour, float InNight)
	{
		return FMath::Max(GetBrightness(InHour), FMath::Clamp(InNight, 0.f, 1.f));
	}
}
