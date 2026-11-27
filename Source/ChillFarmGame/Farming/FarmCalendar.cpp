#include "FarmCalendar.h"

#define LOCTEXT_NAMESPACE "FarmCalendar"


float FarmCalendar::ToClockHour(float InTimeOfDay01, float InStartHour, float InEndHour)
{
	return FMath::Lerp(InStartHour, InEndHour, FMath::Clamp(InTimeOfDay01, 0.f, 1.f));
}

float FarmCalendar::WrapHour(float InHour)
{
	const float Wrapped = FMath::Fmod(InHour, 24.f);
	return Wrapped < 0.f ? Wrapped + 24.f : Wrapped;
}

EFarmSeason FarmCalendar::GetSeason(int32 InDay)
{
	const int32 DayInYear = (FMath::Max(1, InDay) - 1) % DaysPerYear;
	return static_cast<EFarmSeason>(DayInYear / DaysPerSeason);
}

int32 FarmCalendar::GetDayOfSeason(int32 InDay)
{
	return (FMath::Max(1, InDay) - 1) % DaysPerSeason + 1;
}

int32 FarmCalendar::GetYear(int32 InDay)
{
	return (FMath::Max(1, InDay) - 1) / DaysPerYear + 1;
}

float FarmCalendar::GetYearFraction(int32 InDay, float InTimeOfDay01)
{
	const float Days = static_cast<float>((FMath::Max(1, InDay) - 1) % DaysPerYear) + FMath::Clamp(InTimeOfDay01, 0.f, 1.f);
	return FMath::Frac(Days / DaysPerYear);
}

float FarmCalendar::GetMoonPhase01(int32 InDay, float InTimeOfDay01)
{
	const float Days = static_cast<float>(FMath::Max(1, InDay) - 1) + FMath::Clamp(InTimeOfDay01, 0.f, 1.f);
	return FMath::Frac(Days / LunarCycleDays + FirstMorningMoonPhase);
}

float FarmCalendar::GetMoonIllumination(float InMoonPhase01)
{
	return 0.5f * (1.f - FMath::Cos(UE_TWO_PI * InMoonPhase01));
}

FText FarmCalendar::GetSeasonName(EFarmSeason InSeason)
{
	switch (InSeason)
	{
	case EFarmSeason::Spring: return LOCTEXT("Spring", "Spring");
	case EFarmSeason::Summer: return LOCTEXT("Summer", "Summer");
	case EFarmSeason::Autumn: return LOCTEXT("Autumn", "Autumn");
	case EFarmSeason::Winter: return LOCTEXT("Winter", "Winter");
	}
	return FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
