#include "Birthdays.h"

namespace Birthdays
{
	int32 GetDayOfYear(int32 InVillager)
	{
		// A negative villager does not exist, so it has no birthday.
		if (InVillager < 0) return 0;
		return (InVillager * BirthdayStride) % DaysPerYear + 1;
	}

	bool IsBirthday(int32 InVillager, int32 InDay)
	{
		if (InDay < 1) return false;

		const int32 DayOfYear = GetDayOfYear(InVillager);
		if (DayOfYear == 0) return false;

		// Days of the year repeat every year, so day 113 is day 1.
		return ((InDay - 1) % DaysPerYear) + 1 == DayOfYear;
	}
}
