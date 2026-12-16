#include "ProgressText.h"

namespace ProgressText
{
	FString Format(int32 InCurrent, int32 InMax)
	{
		const auto Max = FMath::Max(0, InMax);
		const auto Current = FMath::Clamp(InCurrent, 0, Max);
		return FString::Printf(TEXT("%d / %d"), Current, Max);
	}
}
