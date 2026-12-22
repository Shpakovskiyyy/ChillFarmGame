#pragma once

#include "CoreMinimal.h"

class UFarmerComponent;

// Pays for a building's upgrade out of the farmer's pockets. What it costs is BuildingCost's.
namespace BuildingPayment
{
	// Whether the farmer carries both the gold and the wood for the upgrade to InTier.
	CHILLFARMGAME_API bool CanPay(const UFarmerComponent& InFarmer, int32 InTier);

	// Takes the gold and the wood, or neither.
	CHILLFARMGAME_API bool Pay(UFarmerComponent& InFarmer, int32 InTier);
}
