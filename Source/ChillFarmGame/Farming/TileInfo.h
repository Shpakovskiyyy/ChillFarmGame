#pragma once

#include "CoreMinimal.h"
#include "TileData.h"

struct FPlantedCrop;
struct FTileResource;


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

	// InGrowthSpeed is what a watered night is worth to the crop (UCropSubsystem::GetGrowthSpeed).
	// Title: the surface ("Farmland", "Grass slope"). Lines, each only when it applies: the crop and
	// how far it is from ripe, its speed and health when they are not normal, whether farmland is watered, the soil, the resource standing on the tile
	// (or that something does, for an occupied tile without one: a station).
	CHILLFARMGAME_API FTileDescription Describe(const FTileData& InTile, const FPlantedCrop* InCrop, const FTileResource* InResource = nullptr,
		float InGrowthSpeed = 1.f);
}
