#pragma once

#include "CoreMinimal.h"

// How many loaves a batch can bake from what the farmer brings.
namespace BreadOven
{
	// Flour needed for one loaf.
	inline constexpr int32 FlourPerLoaf = 2;

	// Wood needed for one loaf.
	inline constexpr int32 WoodPerLoaf = 1;

	// The most loaves one batch holds.
	inline constexpr int32 MaxLoaves = 6;

	// How many loaves a batch bakes: limited by flour and wood, negative amounts count as 0,
	// never more than MaxLoaves.
	CHILLFARMGAME_API int32 Loaves(int32 InFlour, int32 InWood);
}
