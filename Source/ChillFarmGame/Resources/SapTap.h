#pragma once

#include "CoreMinimal.h"

// How much sap the tapped trees have collected. A pure rule: it takes plain numbers and returns a
// number, never touching the world, so nothing is saved and the result depends only on its inputs.
namespace SapTap
{
	// Whole days a tree needs to give one litre.
	inline constexpr int32 DaysPerLitre = 2;

	// Most litres the tank holds at once.
	inline constexpr int32 TankCapacity = 20;

	// Litres the trees have collected after InDays whole days: each tree gives 1 litre every
	// DaysPerLitre whole days, the tank caps at TankCapacity, and negative days count as 0.
	CHILLFARMGAME_API int32 Litres(int32 InDays, int32 InTrees);
}
