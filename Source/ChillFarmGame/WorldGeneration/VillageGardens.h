#pragma once

#include "CoreMinimal.h"

class UCropType;


struct FGardenCrop
{
	FIntPoint Tile = FIntPoint::ZeroValue;
	const UCropType* Type = nullptr;
	int32 Stage = 0;
};

// What grows in a town's gardens: a pure rule over the day and the seed, only for show. Nobody waters or harvests it,
// and no save holds it.
namespace VillageGardens
{
	// Rows of the season's crops, each row one kind, a few tiles left bare. They come up through the season and are ripe
	// for the end of it. Nothing grows in a season without crops.
	CHILLFARMGAME_API TArray<FGardenCrop> Plant(TConstArrayView<FIntPoint> InGardens, int32 InDay, int32 InSeed);
}
