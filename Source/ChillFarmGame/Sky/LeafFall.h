#pragma once

#include "CoreMinimal.h"

// How many falling leaves drift through the air on an autumn day. Like the weather and the storm
// damage, it is decided by the day number alone, so nothing is saved and a load gives the same result.
namespace LeafFall
{
	// The falling leaf amount on one autumn day: flat at the early-season value for days 1 to 7, a
	// straight line up to 1.0 by day 21, then flat 1.0 until day 28. Days outside 1..28 give 0.
	CHILLFARMGAME_API float Amount(int32 InAutumnDay);
}
