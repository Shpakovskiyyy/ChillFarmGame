#include "ShopHours.h"

namespace ShopHours
{
	int32 GetWeekday(int32 InDay)
	{
		return (InDay - 1) % 7;
	}

	bool IsOpen(int32 InDay, float InClockHour, const FShopHours& InHours)
	{
		if (GetWeekday(InDay) == InHours.ClosedWeekday) return false;
		return InClockHour >= InHours.Open && InClockHour < InHours.Close;
	}

	int32 NextOpenDay(int32 InDay, const FShopHours& InHours)
	{
		for (int32 Day = InDay + 1; ; ++Day) if (GetWeekday(Day) != InHours.ClosedWeekday) return Day;
	}
}
