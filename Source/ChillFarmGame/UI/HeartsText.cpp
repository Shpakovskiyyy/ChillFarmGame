#include "HeartsText.h"

namespace HeartsText
{
	FString Format(int32 InPoints)
	{
		// Integer division floors, so 249 points read 0 hearts and 250 read 1; clamp guards
		// negative input and the cap at MaxHearts.
		const auto Hearts = FMath::Clamp(InPoints / PointsPerHeart, 0, MaxHearts);
		return Hearts == 1 ? FString(TEXT("1 heart")) : FString::Printf(TEXT("%d hearts"), Hearts);
	}
}
