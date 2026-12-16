#pragma once

#include "CoreMinimal.h"

#include "FarmTool.h"
#include "TileFarming.h"

class UCropType;
class UFarmerComponent;


// What a farm action did.
struct FFarmActionResult
{
	bool bDone = false;

	// For a harvest: what was picked and how much.
	const UCropType* Crop = nullptr;
	int32 Yield = 0;
};


// Does farm actions on the world: the crops, the tiles and the farmer's inventory. The rules are
// TileFarming's; energy, reach and animation are the caller's (UFarmActionAbility, the controller).
namespace FarmActions
{
	// What the rules need to know about the tile besides its data, for this farmer and tool.
	CHILLFARMGAME_API TileFarming::FFarmActionInput MakeInput(const UFarmerComponent& InFarmer, const FIntPoint& InTile, const FFarmToolSlot& InSlot);

	// Harvests into the inventory, plants a carried seed, tills or waters. Not done, and nothing
	// changed, when the tile does not allow it.
	CHILLFARMGAME_API FFarmActionResult Execute(UFarmerComponent& InFarmer, TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot);
}
