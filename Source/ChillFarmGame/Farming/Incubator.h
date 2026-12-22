#pragma once

#include "CoreMinimal.h"
#include "Incubator.generated.h"

// Which animal an egg belongs to. Reflected, so the save stores it by name.
UENUM()
enum class EIncubatorEgg : uint8 { Chicken, Duck, Goose };

// Pure rules for the egg incubator: how long an egg takes and how close it is to hatching.
namespace Incubator
{
	// Tunables in enum order (Chicken, Duck, Goose): the day count each egg needs to hatch.
	inline constexpr int32 HatchDays[3] = { 3, 4, 5 };

	// How many days an egg of this kind needs to hatch.
	CHILLFARMGAME_API int32 DaysToHatch(EIncubatorEgg InEgg);

	// Days left on the egg: HatchDays minus the nights slept, never below 0. A today earlier
	// than the day placed counts as the day placed.
	CHILLFARMGAME_API int32 DaysLeft(EIncubatorEgg InEgg, int32 InDayPlaced, int32 InToday);

	// Whether the egg has hatched: nothing left to wait for.
	CHILLFARMGAME_API bool IsReady(EIncubatorEgg InEgg, int32 InDayPlaced, int32 InToday);
}
