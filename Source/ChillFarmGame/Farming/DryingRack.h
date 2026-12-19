#pragma once

#include "CoreMinimal.h"

// How long items on a drying rack take to dry. A pure rule over the number of hours on the rack and
// the weather: nothing is stored, nothing touches the world.
namespace DryingRack
{
	// The hours to dry in clear weather.
	inline constexpr int32 ClearHoursNeeded = 8;

	// The hours to dry in rain: damp air slows the drying.
	inline constexpr int32 RainHoursNeeded = 14;

	// How many hours an item needs before it is dry: RainHoursNeeded in rain, ClearHoursNeeded otherwise.
	CHILLFARMGAME_API int32 HoursNeeded(bool bRain);

	// Whether an item that has had InHours on the rack is dry. A negative count counts as 0, so it
	// is dry only if that already meets the hours needed (which it never does for these tunables).
	CHILLFARMGAME_API bool IsDry(int32 InHours, bool bRain);
}
