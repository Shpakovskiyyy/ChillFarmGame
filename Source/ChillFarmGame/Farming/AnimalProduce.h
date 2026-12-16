#pragma once

#include "CoreMinimal.h"

// How many eggs a hen lays in a day. Like the weather, it is decided by the day number and the
// hen's happiness only, so nothing is saved and a load gives the same result.
namespace AnimalProduce
{
	// Happiness is clamped to 0..100. 70 or more lays 1 egg every day; 30 to 69 lays 1 egg on even
	// days and 0 on odd days; below 30 lays 0. A day below 1 lays 0.
	CHILLFARMGAME_API int32 EggsFor(int32 InHappiness, int32 InDay);
}
