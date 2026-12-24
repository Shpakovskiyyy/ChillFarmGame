#include "VillageSchedule.h"

#include "Birthdays.h"

namespace VillageSchedule
{
	FShopHours GetShopHours()
	{
		FShopHours Hours;
		Hours.ClosedWeekday = 2;
		return Hours;
	}

	EVillagerLocation GetPlace(int32 InVillager, int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours)
	{
		// Early morning and evening: everyone is home.
		if (InClockHour < HomeBeforeHour || InClockHour >= HomeFromHour) return EVillagerLocation::Home;

		// A villager spends their birthday at home, and comes out later whatever the weather: that is when they can be
		// given a present.
		if (Birthdays::IsBirthday(InVillager, InDay)) return InClockHour < BirthdayPartyStart ? EVillagerLocation::Home : EVillagerLocation::Square;

		// On the closed weekday the shop shutters, so work becomes the square (or home in the rain).
		if (ShopHours::GetWeekday(InDay) == InHours.ClosedWeekday)
		{
			if (InClockHour >= ClosedDaySquareStart && InClockHour < ClosedDaySquareEnd)
			{
				return bRaining ? EVillagerLocation::Home : EVillagerLocation::Square;
			}
			return EVillagerLocation::Home;
		}

		const auto WorkInRain = InVillager < ShopkeeperCount ? EVillagerLocation::Work : EVillagerLocation::Home;

		// Lunch break: out of the shop, so the square, or home in the rain.
		if (InClockHour >= LunchStart && InClockHour < LunchEnd)
		{
			return bRaining ? WorkInRain : EVillagerLocation::Square;
		}

		if (ShopHours::IsOpen(InDay, InClockHour, InHours)) return bRaining ? WorkInRain : EVillagerLocation::Work;

		return bRaining ? EVillagerLocation::Home : EVillagerLocation::Square;
	}

	TArray<int32> InSquare(int32 InDay, float InClockHour, bool bRaining)
	{
		const FShopHours DefaultHours;
		TArray<int32> Result;
		for (int32 Villager = 0; Villager < VillagerCount; ++Villager)
		{
			if (GetPlace(Villager, InDay, InClockHour, bRaining, DefaultHours) == EVillagerLocation::Square) Result.Add(Villager);
		}
		return Result;
	}
}
