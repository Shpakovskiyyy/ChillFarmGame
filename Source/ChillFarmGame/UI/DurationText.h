#pragma once

#include "CoreMinimal.h"

// How a duration in minutes is written for the player. Pure text: no world, no save.
namespace DurationText
{
	// "N min" under an hour, "N h" for whole hours, "N h M min" otherwise. Zero and negative
	// read as "0 min".
	CHILLFARMGAME_API FString Format(int32 InMinutes);
}
