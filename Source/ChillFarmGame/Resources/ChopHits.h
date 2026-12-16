#pragma once

#include "CoreMinimal.h"

// How many hits a resource takes before it breaks. A pure rule: it takes numbers and returns a
// number, and never touches the world.
namespace ChopHits
{
	// Hits to break one resource: power is 1 + tool level (a negative level counts as 0), and the
	// hits are toughness divided by power, rounded up. Toughness of 0 or less needs no hits.
	CHILLFARMGAME_API int32 Get(int32 InToughness, int32 InToolLevel);
}
