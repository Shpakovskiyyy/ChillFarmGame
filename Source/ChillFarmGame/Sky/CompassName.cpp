#include "CompassName.h"

namespace CompassNames
{
	ECompassPoint Get(float InYawDegrees)
	{
		// One point per 45 degrees, so the index is the nearest 45-degree step, wrapped into 0..7.
		// floor(-0.5) is -1, which the modulo normalises to 7, keeping negative yaws on the same ring.
		const int32 Index = FMath::FloorToInt32(InYawDegrees / 45.f + 0.5f);
		return static_cast<ECompassPoint>(((Index % 8) + 8) % 8);
	}
}
