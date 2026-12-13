#pragma once

#include "CoreMinimal.h"

// When a village shop is open. Pure rules on the day number and the clock hour, so nothing is saved
// and every load gives the same answer.
struct CHILLFARMGAME_API FShopHours
{
	// Clock hours 6..26, as in FarmCalendar. The shop is open from Open (included) to Close (excluded).
	float Open = 9.f;
	float Close = 17.f;

	// Weekday index (0..6, day 1 is weekday 0) the shop is closed. -1 never closes.
	int32 ClosedWeekday = 6;
};

namespace ShopHours
{
	// The weekday index of a day number: day 1 is 0, a week is 7 days.
	CHILLFARMGAME_API int32 GetWeekday(int32 InDay);

	// Whether the shop is open at this clock hour on this day number.
	CHILLFARMGAME_API bool IsOpen(int32 InDay, float InClockHour, const FShopHours& InHours);

	// The first day number after InDay that is not the closed weekday.
	CHILLFARMGAME_API int32 NextOpenDay(int32 InDay, const FShopHours& InHours);
}
