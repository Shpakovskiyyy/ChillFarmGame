#pragma once

#include "CoreMinimal.h"

#include "FarmInventory.h"


// What every item can tell about itself, whether it comes from a crop or not.
namespace ItemRules
{
	// "Carrot", "Good Carrot", "Carrot seeds", "Carrot preserves", "Wood".
	CHILLFARMGAME_API FText GetName(const FItemKey& InItem);

	// Money one brings when shipped; 0 cannot be shipped. Seeds are not bought back.
	CHILLFARMGAME_API int32 GetSellPrice(const FItemKey& InItem);

	// Whether it goes into the shipping bin with "Ship all".
	CHILLFARMGAME_API bool ShipsWithAll(const FItemKey& InItem);

	// Whether it can be put into the shipping bin at all.
	CHILLFARMGAME_API bool CanShip(const FItemKey& InItem);
}
