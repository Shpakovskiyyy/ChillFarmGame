#pragma once

#include "CoreMinimal.h"
#include "TileGridLayout.h"
#include "VillageLayout.h"


// The finished model of a village building: a pure rule, so whoever draws a village and the smoke over it agree.
namespace VillageModels
{
	struct FLook
	{
		// A name of FarmModels.
		FName Name;
		FVector Scale = FVector::OneVector;
		// The top of the chimney in the model's own space.
		TOptional<FVector> Chimney;
	};

	// The model fills its footprint, whatever size that has. Houses differ by where they stand. Without a name for the
	// town's kinds that have no model yet.
	CHILLFARMGAME_API FLook GetLook(const FVillageBuilding& InBuilding, float InTileSize);

	// Models face +Y, buildings the way the layout turned them.
	CHILLFARMGAME_API FTransform GetTransform(const FVillageBuilding& InBuilding, const FTileGridLayout& InLayout, uint8 InGroundLevel);

	// Where smoke leaves a house: the chimney of its model, or of its box while the model is missing. Unset without a chimney.
	CHILLFARMGAME_API TOptional<FVector> FindSmoke(const FVillageBuilding& InBuilding, const FTileGridLayout& InLayout, uint8 InGroundLevel);
}
