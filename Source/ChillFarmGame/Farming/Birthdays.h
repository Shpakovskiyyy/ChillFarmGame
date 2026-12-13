#pragma once

#include "CoreMinimal.h"

// Which day of the year a villager celebrates a birthday. Like the weather, it is decided by the
// villager alone, so nothing is saved and a load gives the same result.
namespace Birthdays
{
	// The length of a year in days.
	inline constexpr int32 DaysPerYear = 112;
	// How far apart neighbouring villagers' birthdays fall, so they spread over the year.
	inline constexpr int32 BirthdayStride = 37;

	// The day of the year of a villager's birthday, 1..112. A negative villager has day of year 0
	// and never has a birthday.
	CHILLFARMGAME_API int32 GetDayOfYear(int32 InVillager);

	// Whether a day of the year is a villager's birthday. A day below 1 is never a birthday;
	// days beyond the year wrap around (day 113 is day 1).
	CHILLFARMGAME_API bool IsBirthday(int32 InVillager, int32 InDay);
}
