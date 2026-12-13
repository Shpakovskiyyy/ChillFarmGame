#pragma once

#include "CoreMinimal.h"

// Which compass point a yaw faces. Yaw 0 is East and yaw grows towards South, so the enum order
// is East, SouthEast, South, ... This is a pure rule: no state, no world.
enum class ECompassPoint : uint8 { East, SouthEast, South, SouthWest, West, NorthWest, North, NorthEast };

namespace CompassNames
{
	// The compass point nearest to a yaw. Each point covers 22.5 degrees either side of its own
	// 45-degree step, so 22 is East and 23 is SouthEast. Negative yaws and yaws over 360 wrap round.
	CHILLFARMGAME_API ECompassPoint Get(float InYawDegrees);
}
