#pragma once

#include "CoreMinimal.h"

// How worn every walked tile is, with the rules of PathWear. Plain data, no world: UPathWearSubsystem owns one
// and knows which tiles can wear. A tile with no wear left is not in the map.
struct CHILLFARMGAME_API FPathWearMap
{
public:
	// The farmer stepped onto the tile. True when that made it trodden.
	bool Step(const FIntPoint& InTile);

	// Every tile heals a little. Returns whether any tile is no longer trodden.
	bool PassNight();

	// Forgets the tile's wear. True when it was trodden.
	bool Clear(const FIntPoint& InTile);
	void Reset() { Wear.Reset(); }

	// Puts a saved value back, cut to what a tile can hold.
	void Set(const FIntPoint& InTile, int32 InWear);

	int32 Get(const FIntPoint& InTile) const { return Wear.FindRef(InTile); }
	bool IsTrodden(const FIntPoint& InTile) const;
	const TMap<FIntPoint, int32>& GetAll() const { return Wear; }

private:
	TMap<FIntPoint, int32> Wear;
};
