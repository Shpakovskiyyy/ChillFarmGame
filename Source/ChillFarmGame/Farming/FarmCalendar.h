#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.generated.h"


UENUM(BlueprintType)
enum class EFarmSeason : uint8
{
	Spring,
	Summer,
	Autumn,
	Winter,
};


// The calendar behind the day number: clock hours, seasons and the moon.
//
// Everything here is derived from the day number and the time of day, so nothing new is saved and
// a loaded farm is in the same season and moon phase. The sky uses it for sunrise, sunset and the
// moon; crops and weather can use the same seasons later.
namespace FarmCalendar
{
	inline constexpr int32 DaysPerSeason = 28;
	inline constexpr int32 SeasonsPerYear = 4;
	inline constexpr int32 DaysPerYear = DaysPerSeason * SeasonsPerYear;

	// The playable day runs from 6:00 to 2:00 the next night. Hours past midnight count on (26 is 2:00),
	// so the clock never runs backwards within one day.
	inline constexpr float DayStartHour = 6.f;
	inline constexpr float DayEndHour = 26.f;

	// Real lunar month length; it does not divide the season, so full moons wander through the calendar.
	inline constexpr float LunarCycleDays = 29.5f;

	// Where the moon is on the first morning: a waxing crescent, so the first evenings have some moon.
	inline constexpr float FirstMorningMoonPhase = 0.15f;

	// UDayCycleSubsystem::GetTimeOfDay01 (0 at dawn, 1 at the end of the day) as a clock hour, 6 to 26.
	CHILLFARMGAME_API float ToClockHour(float InTimeOfDay01, float InStartHour = DayStartHour, float InEndHour = DayEndHour);

	// A clock hour wrapped to 0..24 for showing it.
	CHILLFARMGAME_API float WrapHour(float InHour);

	// Day 1 is the first day of spring; the seasons repeat every DaysPerYear.
	CHILLFARMGAME_API EFarmSeason GetSeason(int32 InDay);

	// 1 on the first day of each season.
	CHILLFARMGAME_API int32 GetDayOfSeason(int32 InDay);

	// 1 for the first year.
	CHILLFARMGAME_API int32 GetYear(int32 InDay);

	// How far through the year this moment is, 0..1: 0 is the morning of the first day of spring.
	CHILLFARMGAME_API float GetYearFraction(int32 InDay, float InTimeOfDay01);

	// 0 new moon, 0.25 first quarter, 0.5 full moon, 0.75 last quarter.
	CHILLFARMGAME_API float GetMoonPhase01(int32 InDay, float InTimeOfDay01);

	// Lit part of the moon's disk as seen from the ground: 0 at new moon, 1 at full moon.
	CHILLFARMGAME_API float GetMoonIllumination(float InMoonPhase01);

	CHILLFARMGAME_API FText GetSeasonName(EFarmSeason InSeason);
}
