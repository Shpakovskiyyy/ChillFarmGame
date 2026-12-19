#include "DistanceText.h"

namespace DistanceText
{
	FString Format(int32 InMeters)
	{
		if (InMeters < 1000)
		{
			return FString::Printf(TEXT("%d m"), FMath::Max(InMeters, 0));
		}
		// Round down to one decimal: 1500 -> 1.5, 1999 -> 1.9.
		const int32 Tenths = InMeters / 100;
		return FString::Printf(TEXT("%d.%d km"), Tenths / 10, Tenths % 10);
	}
}
