#include "VillageLetters.h"

#include "Birthdays.h"
#include "Festivals.h"

namespace VillageLetters
{
	int32 Post(TArray<FMailLetter>& InOutBox, int32 InDay, int32 InVillagers)
	{
		// A day below 1 does not exist; without this the festival rule would clamp it to day 1
		// and post the Flower Fair letter on a day that never happens.
		if (InDay < 1) return 0;

		int32 Added = 0;

		// Festival reminder, only on the day exactly FestivalReminderDays ahead, with the
		// festival's absolute day number in the id.
		if (Festivals::GetDaysUntilNext(InDay) == FestivalReminderDays)
		{
			const int32 FestivalDay = InDay + FestivalReminderDays;
			const FString Name = Festivals::GetName(FestivalDay);
			const FString Id = FString::Printf(TEXT("Festival_%s_%d"), *Name, FestivalDay);
			if (Mailbox::Send(InOutBox, Id, InDay)) ++Added;
		}

		// Birthday letters for tomorrow, in villager order. The day number is absolute, so it
		// keeps growing past the end of a year (day 113 is the first day of year 2).
		const int32 Tomorrow = InDay + 1;
		for (int32 Villager = 0; Villager < InVillagers; ++Villager)
		{
			if (Birthdays::IsBirthday(Villager, Tomorrow))
			{
				const FString Id = FString::Printf(TEXT("Birthday_%d_%d"), Villager, Tomorrow);
				if (Mailbox::Send(InOutBox, Id, InDay)) ++Added;
			}
		}

		return Added;
	}
}
