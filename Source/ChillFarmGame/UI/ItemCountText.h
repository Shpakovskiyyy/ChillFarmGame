#pragma once

#include "CoreMinimal.h"

// Display text for a stack count. Pure formatting, no world state: the same count always gives
// the same text. Bands: 1 or less is empty, 2..999 is the plain number, 1000..9999 is one
// decimal of thousands (rounded down) with "k", 10000 and above is whole thousands with "k".
namespace ItemCountText
{
	CHILLFARMGAME_API FString Format(int32 InCount);
}
