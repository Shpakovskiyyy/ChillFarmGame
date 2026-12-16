#include "DurationText.h"

namespace DurationText
{
	FString Format(int32 InMinutes)
	{
		const int32 Minutes = FMath::Max(0, InMinutes);
		if (Minutes < 60) return FString::Printf(TEXT("%d min"), Minutes);

		const int32 Hours = Minutes / 60;
		const int32 Remainder = Minutes % 60;
		if (Remainder == 0) return FString::Printf(TEXT("%d h"), Hours);
		return FString::Printf(TEXT("%d h %d min"), Hours, Remainder);
	}
}
