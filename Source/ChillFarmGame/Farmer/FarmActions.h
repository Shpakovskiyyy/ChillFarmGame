#pragma once

#include "CoreMinimal.h"

#include "FarmTool.h"
#include "HarvestQuality.h"
#include "TileFarming.h"

class UCropType;
class UFarmerComponent;
class UItemType;


// What a farm action did.
struct FFarmActionResult
{
	bool bDone = false;

	// For a harvest: what was picked and how much.
	const UCropType* Crop = nullptr;
	int32 Yield = 0;
	EHarvestQuality Quality = EHarvestQuality::Normal;

	// For a felled tree, a broken rock, a rotten crop or pulled weeds: what it gave, Yield of them.
	const UItemType* Item = nullptr;
	// For one that still stands: the hits it takes yet.
	int32 HitsLeft = 0;

	// How many tiles were worked: an upgraded tool does several at once.
	int32 Tiles = 0;

	// The work brought the farmer to the next level.
	bool bLevelUp = false;
};


// Why the farmer cannot do an action now, whatever the tile.
enum class EFarmActionBlock : uint8
{
	None,
	ToolBroken,
	CanEmpty,
	TooTired,
};


// Does farm actions on the world: the crops, the tiles and the farmer's inventory. The rules are
// TileFarming's; energy, reach and animation are the caller's (UFarmActionAbility, the controller).
namespace FarmActions
{
	// What the rules need to know about the tile besides its data, for this farmer and tool.
	CHILLFARMGAME_API TileFarming::FFarmActionInput MakeInput(const UFarmerComponent& InFarmer, const FIntPoint& InTile, const FFarmToolSlot& InSlot);

	// The axis direction an upgraded tool works along: from the farmer's tile towards the target, along the
	// longer axis. On the farmer's own tile it is where they look.
	CHILLFARMGAME_API FIntPoint GetFacing(const FIntPoint& InStanding, const FIntPoint& InTarget, const FVector& InForward);

	// The tiles one use of the tool works, the target first: more than one only for an upgraded hoe or can.
	// Leaves out tiles that do not allow the action or lie at another height, and stops when the can runs out.
	CHILLFARMGAME_API TArray<FIntPoint> GetTiles(const UFarmerComponent& InFarmer, TileFarming::EFarmAction InAction, const FIntPoint& InTarget, const FIntPoint& InFacing);

	// Harvests into the inventory, plants a carried seed, clears weeds, tills, waters, fills the can or hits a tree or rock, spreads carried compost or picks pests off. Not done, and
	// nothing changed, when the target does not allow it. InFacing is GetFacing's; none works only the target.
	CHILLFARMGAME_API FFarmActionResult Execute(UFarmerComponent& InFarmer, TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot,
		const FIntPoint& InFacing = FIntPoint::ZeroValue);
}
