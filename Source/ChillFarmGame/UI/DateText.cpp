#include "DateText.h"

namespace DateText
{
	FString Format(int32 InDay)
	{
		const auto Season = FarmCalendar::GetSeasonName(FarmCalendar::GetSeason(InDay));
		const auto DayOfSeason = FarmCalendar::GetDayOfSeason(InDay);
		const auto Year = FarmCalendar::GetYear(InDay);
		return FString::Printf(TEXT("%s %d, Year %d"), *Season.ToString(), DayOfSeason, Year);
	}
}
