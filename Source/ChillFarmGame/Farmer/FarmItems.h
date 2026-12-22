#pragma once

#include "CoreMinimal.h"

class UFishType;
class UItemType;


// The item assets the game code names itself. Made by .claude/scripts/make_farm_items.py.
namespace FarmItems
{
	// The egg a hen lays. Null, with a warning, while its asset is missing.
	CHILLFARMGAME_API const UItemType* GetEgg();

	// Every fish that can bite; without the missing ones.
	CHILLFARMGAME_API TArray<const UFishType*> GetFish();
}
