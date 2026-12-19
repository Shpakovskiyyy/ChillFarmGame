#include "AmPmText.h"

namespace AmPmText
{
	FString Format(int32 InHour, int32 InMinute)
	{
		// Positive modulo, so both 24 and -1 become 0 and 23.
		const int32 Hour = ((InHour % 24) + 24) % 24;
		const int32 Minute = FMath::Clamp(InMinute, 0, 59);
		const int32 Hour12 = (Hour % 12 == 0) ? 12 : (Hour % 12);
		const TCHAR* Suffix = (Hour < 12) ? TEXT("AM") : TEXT("PM");
		return FString::Printf(TEXT("%d:%02d %s"), Hour12, Minute, Suffix);
	}
}
