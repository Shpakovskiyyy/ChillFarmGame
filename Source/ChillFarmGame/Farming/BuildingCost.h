#pragma once

#include "CoreMinimal.h"

// What upgrading a building to the next tier costs. Pure rules over a tier number: they touch no world
// and keep no state, so a load always gives the same cost.
namespace BuildingCost
{
	// The gold cost of an upgrade to InTier, or -1 if that tier does not exist.
	CHILLFARMGAME_API int32 Gold(int32 InTier);

	// The wood cost of an upgrade to InTier, or -1 if that tier does not exist.
	CHILLFARMGAME_API int32 Wood(int32 InTier);

	// Whether the given gold and wood cover the upgrade to InTier. False when the tier does not exist.
	CHILLFARMGAME_API bool CanAfford(int32 InTier, int32 InGold, int32 InWood);
}
