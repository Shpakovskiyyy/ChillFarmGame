#pragma once

#include "CoreMinimal.h"

// How full the farmer's stamina is when a day starts, decided only by the hour they went to bed.
// Nothing is saved: the rule is a pure function of the hour.
namespace Bedtime
{
	// The stamina a full night of sleep restores, per hour the farmer went to bed.
	CHILLFARMGAME_API int32 Stamina(int32 InBedHour);
}
