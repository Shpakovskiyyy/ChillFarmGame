#pragma once

#include "CoreMinimal.h"

// How many litres of milk an animal gives in a day. A pure rule: it only reads its inputs, never
// touches the world, and nothing in the game calls it yet.
namespace MilkYield
{
	// Litres a fed animal gives with no hearts and no brushing.
	inline constexpr int32 BaseYield = 4;

	// The hearts value counts as at most this many.
	inline constexpr int32 MaxHearts = 10;

	// Litres a day: 0 when the animal is not fed. Otherwise a base yield plus one litre for every
	// full third of a heart, plus one when the animal was brushed. Hearts count as 0..10.
	CHILLFARMGAME_API int32 Litres(int32 InHearts, bool bFed, bool bBrushed);
}
