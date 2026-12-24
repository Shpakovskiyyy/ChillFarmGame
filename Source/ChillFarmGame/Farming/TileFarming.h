#pragma once

#include "CoreMinimal.h"
#include "TileData.h"
#include "TileMutation.h"


// What the player's tool does to a tile.
//
// Pure rules: they read one tile's data and describe the change, they never touch the world.
// The caller applies the result through UTileWorldSubsystem::MutateTile, so every gameplay edit
// goes through the same path as everything else (history, visuals, a future save).
namespace TileFarming
{
	// What the single "use" action does on a tile, in the order the farming loop goes through.
	enum class EFarmAction : uint8
	{
		None,
		Harvest,
		Till,
		Plant,
		Water,
		// Fills the watering can at a water tile. The tile does not change.
		Refill,
		// Pulls the weeds off neglected farmland (UFarmlandRevertSubsystem::ClearWeeds). The tile does not change.
		ClearWeeds,
		// Hits the tree on the tile with the axe, or the rock with the pickaxe. The last hit clears the tile.
		Chop,
		Mine,
		// Casts the rod onto a water tile (UFishingAbility). The tile does not change.
		Fish,
		// Works compost into a field and feeds the crop on it. Only from the tile wheel, never by a tap.
		Fertilize,
		// Digs up a crop that still grows; the seed is lost and the field stays. Only from the tile wheel, never by a tap.
		DigUp,
		// Berries off a bush, or herbs and mushrooms off the ground (UWildSubsystem).
		Pick,
		// Picks the pests off a growing crop, by hand (UCropSubsystem::ClearPests). The tile does not change.
		ClearPests,
	};

	// What the use action knows about the tile besides its data.
	struct FFarmActionInput
	{
		bool bHasCrop = false;
		bool bCropRipe = false;
		bool bHasSeed = false;
		// The farmer's watering can is not full.
		bool bCanHasRoom = false;
		// Weeds grow on the tile. On dirt they are tilled under instead of pulled.
		bool bHasWeeds = false;
		bool bHasTree = false;
		bool bHasRock = false;
		bool bHasCompost = false;
		// Something wild to pick.
		bool bHasPick = false;
		// The crop on the tile would still grow faster with compost.
		bool bCropTakesCompost = false;
		bool bCropHasPests = false;
	};

	// Grass and dirt can be tilled into farmland, unless something stands on them or they are a slope.
	CHILLFARMGAME_API bool CanTill(const FTileData& InTile);
	CHILLFARMGAME_API FTileMutation MakeTill();

	// Amounts added by one pour and one rainy day, in soil water levels.
	CHILLFARMGAME_API int32 GetWaterPourAmount();
	CHILLFARMGAME_API int32 GetRainWaterAmount();

	// Farmland can take another pour until the soil is full.
	CHILLFARMGAME_API bool CanWater(const FTileData& InTile);
	CHILLFARMGAME_API FTileMutation MakeWater(const FTileData& InTile, int32 InAmount);

	// Whether an action can be done on the tile now. None is never allowed.
	CHILLFARMGAME_API bool IsActionAllowed(EFarmAction InAction, const FTileData& InTile, const FFarmActionInput& InInput);

	// Every action the tile allows now, in loop order (harvest, pick, clear weeds, clear pests, till, plant, water, refill, chop, mine, fertilize, dig up).
	CHILLFARMGAME_API TArray<EFarmAction> GetAllowedActions(const FTileData& InTile, const FFarmActionInput& InInput);

	// The single "use" action: harvests a ripe crop, tills what can be tilled, plants on empty
	// farmland, waters a field with room for more. One click is one step of the loop.
	// Never spends compost and never digs up a crop.
	CHILLFARMGAME_API EFarmAction ChooseAction(const FTileData& InTile, const FFarmActionInput& InInput);

	// The tile change an action makes, if any (harvest and plant change crops, refill the can, chop and mine
	// remove the resource), and the
	// step name for the tile history.
	CHILLFARMGAME_API bool MakeActionMutation(EFarmAction InAction, const FTileData& InTile,
		FTileMutation& OutMutation, FName& OutStep);

	inline const FName TillStep = TEXT("Till");
	inline const FName WaterStep = TEXT("Water");
	inline const FName FertilizeStep = TEXT("Fertilize");
	inline const FName OvernightStep = TEXT("Overnight");
	inline const FName RainStep = TEXT("Rain");
}
