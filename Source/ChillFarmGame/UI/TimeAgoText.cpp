#include "TimeAgoText.h"

namespace
{
	// The phrasing boundaries in whole days.
	constexpr int32 DaysPerWeek = 7;
	constexpr int32 WeeksInLongAgo = 4;
}

namespace TimeAgoText
{
	FString Format(int32 InDays)
	{
		if (InDays <= 0) return TEXT("today");
		if (InDays == 1) return TEXT("yesterday");
		if (InDays < DaysPerWeek) return FString::Printf(TEXT("%d days ago"), InDays);
		if (InDays < WeeksInLongAgo * DaysPerWeek)
		{
			const int32 Weeks = InDays / DaysPerWeek;
			return FString::Printf(TEXT("%d week%s ago"), Weeks, Weeks == 1 ? TEXT("") : TEXT("s"));
		}
		return TEXT("long ago");
	}
}
