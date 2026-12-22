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

	// Hearts of affection that earn one extra litre of milk.
	inline constexpr int32 HeartsPerExtraLitre = 3;

	// Litres a day: 0 when the animal is not fed. Otherwise a base yield plus one litre for every
	// full HeartsPerExtraLitre of hearts, plus one when the animal was brushed. Hearts count as
	// 0..MaxHearts.
	CHILLFARMGAME_API int32 Litres(int32 InHearts, bool bFed, bool bBrushed);
}
