#include "Rainbow.h"

namespace Rainbow
{
	bool IsVisible(EWeatherType InYesterday, EWeatherType InToday, float InHour)
	{
		const bool bWetYesterday = InYesterday == EWeatherType::Rain || InYesterday == EWeatherType::Storm;
		const bool bClearToday = InToday == EWeatherType::Clear;
		const bool bMorning = InHour >= 6.f && InHour < 11.f;
		return bWetYesterday && bClearToday && bMorning;
	}
}
