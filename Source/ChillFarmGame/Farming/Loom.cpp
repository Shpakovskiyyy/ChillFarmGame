#include "Loom.h"

namespace Loom
{
	int32 Ready(int32 InWool, int32 InHours)
	{
		const int32 Wool = FMath::Max(InWool, 0);
		const int32 Hours = FMath::Max(InHours, 0);
		return FMath::Min(Hours / HoursPerCloth, Wool);
	}
}
