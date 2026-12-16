#include "PercentText.h"

namespace PercentText
{
	FString Format(float InFraction)
	{
		const int32 Percent = FMath::Clamp(FMath::RoundToInt(InFraction * 100.f), 0, 100);
		return FString::Printf(TEXT("%d%%"), Percent);
	}
}
