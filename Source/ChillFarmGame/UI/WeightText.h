#pragma once

#include "CoreMinimal.h"

// Weight shown to the player: grams under a kilogram, kilograms with one decimal (rounded down)
// from 1000 grams on. 0 or less reads as "0 g".
namespace WeightText
{
	CHILLFARMGAME_API FString Format(int32 InGrams);
}
