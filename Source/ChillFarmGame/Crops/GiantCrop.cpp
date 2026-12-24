#include "GiantCrop.h"

namespace GiantCrop
{
	bool CanForm(int32 InMatureInSquare, int32 InDay)
	{
		const int32 Mature = FMath::Max(InMatureInSquare, 0);
		return Mature >= MatureInSquareNeeded && InDay > 0 && InDay % DayEvery == 0;
	}

	FIntPoint GetOffset(int32 InPart)
	{
		const int32 Index = FMath::Clamp(InPart, 1, NumParts) - 1;
		return FIntPoint(Index % Side - 1, Index / Side - 1);
	}
}
