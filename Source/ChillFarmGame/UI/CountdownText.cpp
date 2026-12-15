#include "CountdownText.h"

namespace CountdownText
{
	// Below here the count reads as a plain number of days, from here on as whole weeks.
	constexpr int32 WeekThreshold = 14;
	constexpr int32 DaysPerWeek = 7;

	FString Make(int32 InDaysUntil)
	{
		if (InDaysUntil < 0) return TEXT("Past");
		if (InDaysUntil == 0) return TEXT("Today");
		if (InDaysUntil == 1) return TEXT("Tomorrow");
		if (InDaysUntil < WeekThreshold) return FString::Printf(TEXT("In %d days"), InDaysUntil);
		return FString::Printf(TEXT("In %d weeks"), InDaysUntil / DaysPerWeek);
	}
}
