#pragma once

#include "CoreMinimal.h"

class UCropType;


// Which tiles a fallen crop seeds. Like the weather, it is decided by the world seed and the day number only,
// so nothing is saved and a load gives the same result.
namespace SelfSeeding
{
	// The chance a fallen crop comes up again where it stood, and on each of the four tiles beside it, per cent.
	// Together less than one new crop for each that falls: an abandoned field thins out and goes to weeds, and
	// leaving crops to rot is no way to farm.
	inline constexpr int32 OwnTileChancePercent = 30;
	inline constexpr int32 BesideChancePercent = 10;

	// Whether a seed of the crop that fell on InFrom comes up on InTo: the same tile or one of the four beside it,
	// never further away.
	CHILLFARMGAME_API bool IsSown(int32 InSeed, int32 InDay, const FIntPoint& InFrom, const FIntPoint& InTo);

	// What comes up where after these crops fell. InCanTake says whether a seed can come up on a tile.
	// A tile that several crops seed keeps its own crop's seed, or else the first in tile order.
	CHILLFARMGAME_API TMap<FIntPoint, const UCropType*> GetSown(int32 InSeed, int32 InDay,
		const TMap<FIntPoint, const UCropType*>& InFallen, TFunctionRef<bool(const FIntPoint&)> InCanTake);
}
