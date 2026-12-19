#pragma once

#include "CoreMinimal.h"

// Short human text for a distance, used wherever the game wants to show how far something is.
namespace DistanceText
{
	// Below 1000 meters: "N m". At or above: kilometers with one decimal, rounded down,
	// e.g. 1500 -> "1.5 km". 0 or less reads as "0 m".
	CHILLFARMGAME_API FString Format(int32 InMeters);
}
