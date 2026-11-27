#pragma once

#include "CoreMinimal.h"
#include "TileData.h"

struct FPlantedCrop;


// What the player is told about a tile: a title and a few short lines.
struct FTileDescription
{
	FText Title;
	TArray<FText> Lines;
};


// Describes a tile and its crop for the info panel above the tile wheel. Pure: it reads data and
// returns text, so the wording is tested without a world.
namespace TileInfo
{
	CHILLFARMGAME_API FText GetTypeName(ETileType InType);

	// Title: the surface ("Farmland", "Grass slope"). Lines, each only when it applies: the crop and
	// how far it is from ripe, whether farmland is watered, the soil, something standing on the tile.
	CHILLFARMGAME_API FTileDescription Describe(const FTileData& InTile, const FPlantedCrop* InCrop);
}
