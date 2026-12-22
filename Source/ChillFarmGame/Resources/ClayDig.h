#pragma once

#include "CoreMinimal.h"

// How much clay one dig gives. A pure rule: it takes the shovel level and a flag, and returns a
// count. The hoe is the shovel (UWildSubsystem).
namespace ClayDig
{
	// The highest shovel level that counts. A level above this gives the same clay as this one.
	inline constexpr int32 MaxShovelLevel = 3;

	// How much clay one dig gives: 1 plus the shovel level, clamped to 0..MaxShovelLevel,
	// doubled when the dig is near water.
	CHILLFARMGAME_API int32 Clay(int32 InShovelLevel, bool bNearWater);
}
