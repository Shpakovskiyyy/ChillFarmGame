#include "GiantCrop.h"

namespace GiantCrop
{
	bool CanForm(int32 InMatureInSquare, int32 InDay)
	{
		const int32 Mature = FMath::Max(InMatureInSquare, 0);
		return Mature >= MatureInSquareNeeded && InDay > 0 && InDay % DayEvery == 0;
	}
}
