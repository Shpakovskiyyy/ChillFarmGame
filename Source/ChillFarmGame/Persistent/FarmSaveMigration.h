#pragma once

#include "CoreMinimal.h"

struct FSavedTile;
struct FTileData;


// What became of a saved tile on a map the generator now makes differently.
enum class ETileCarry : uint8
{
	// The generated tile is the same as when the farm was saved: the saved tile is put back as it was.
	Kept,

	// The generated tile is another one, and what the player did to it was done again on the new ground.
	Redone,

	// The new ground cannot take it (water, a road, a slope, rock under a field), or it was a
	// station's tile: it stays as generated.
	Dropped,
};


// Moving a save onto the same seed's map after generation changed (D44). Pure rules, no world.
namespace FarmSaveMigration
{
	// The tile to put on the new map for a saved one. InGenerated is the tile the generator makes now.
	//
	// Only what play did is carried to changed ground: tilling, watering, clearing a resource, a field
	// gone back to nature. Height, biome, fertility and moisture come from the new map. A field wins over
	// a tree or rock that now grows on it. Occupied set by play is never carried: it marks a station, and
	// the game mode places those again for the new map.
	CHILLFARMGAME_API ETileCarry CarryTile(const FSavedTile& InSaved, const FTileData& InGenerated, FTileData& OutTile);
}
