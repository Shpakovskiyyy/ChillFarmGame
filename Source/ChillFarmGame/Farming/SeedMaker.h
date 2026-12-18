#pragma once

#include "CoreMinimal.h"

// How many seeds harvesting a crop gives. Quality is clamped to 0..3, so one crop gives 1 to 4
// seeds and negative inputs count as 0.
namespace SeedMaker
{
	// Seeds one crop of this quality yields.
	CHILLFARMGAME_API int32 Seeds(int32 InQuality);

	// Seeds harvested crops give in total; negative crops count as 0.
	CHILLFARMGAME_API int32 Total(int32 InQuality, int32 InCrops);
}
