#include "StallRent.h"

namespace StallRent
{
	int32 Rent(int32 InDays)
	{
		if (InDays <= 0) return 0;
		// A week costs less per day than single days, so buy whole weeks first and pay single
		// days only for the remainder.
		return (InDays / 7) * WeekPrice + (InDays % 7) * DayPrice;
	}
}
