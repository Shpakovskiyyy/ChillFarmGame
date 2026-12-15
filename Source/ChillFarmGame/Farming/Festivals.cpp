#include "Festivals.h"

#include "FarmCalendar.h"

namespace Festivals
{
namespace
{
	struct FFestivalDay
	{
		EFarmSeason Season;
		int32 DayOfSeason;
		FString Name;
	};

	// One festival per season, the single source of truth: the day of the year and every answer
	// below are derived from this list, so adding a festival means adding one line here.
	const TArray<FFestivalDay>& GetFestivalDays()
	{
		static const TArray<FFestivalDay> Days = {
			{ EFarmSeason::Spring, 13, TEXT("Flower Fair") },
			{ EFarmSeason::Summer, 14, TEXT("Lantern Night") },
			{ EFarmSeason::Autumn, 16, TEXT("Harvest Fair") },
			{ EFarmSeason::Winter, 25, TEXT("Snow Feast") },
		};
		return Days;
	}

	// The day of the year a festival falls on, 1..FarmCalendar::DaysPerYear.
	int32 GetFestivalYearDay(const FFestivalDay& InFestival)
	{
		return static_cast<int32>(InFestival.Season) * FarmCalendar::DaysPerSeason + InFestival.DayOfSeason;
	}
}

	FString GetName(int32 InDay)
	{
		const EFarmSeason Season = FarmCalendar::GetSeason(InDay);
		const int32 DayOfSeason = FarmCalendar::GetDayOfSeason(InDay);
		for (const FFestivalDay& Festival : GetFestivalDays())
		{
			if (Festival.Season == Season && Festival.DayOfSeason == DayOfSeason) return Festival.Name;
		}
		return FString();
	}

	int32 GetDaysUntilNext(int32 InDay)
	{
		// The same clamping FarmCalendar does, so a day below 1 is the first day of spring.
		const int32 YearDay = (FMath::Max(1, InDay) - 1) % FarmCalendar::DaysPerYear + 1;
		int32 Best = TNumericLimits<int32>::Max();
		for (const FFestivalDay& Festival : GetFestivalDays())
		{
			const int32 Delta = (GetFestivalYearDay(Festival) - YearDay + FarmCalendar::DaysPerYear) % FarmCalendar::DaysPerYear;
			if (Delta == 0) return 0;
			Best = FMath::Min(Best, Delta);
		}
		return Best;
	}
}
