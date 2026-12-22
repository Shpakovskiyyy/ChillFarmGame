#pragma once

#include "CoreMinimal.h"

struct FTileResource;


// A gem in a rock: its weight, and how clear it is (GemValue).
struct FRockGem
{
	int32 Carats = 1;
	int32 Clarity = 0;
};


// Which rocks hold a gem. It follows from the rock's own seed, as with the berry bushes (WildRules): nothing to
// save, and loading a game again never changes what a rock holds.
namespace GemRocks
{
	inline constexpr int32 OneIn = 40;

	CHILLFARMGAME_API TOptional<FRockGem> FindInSeed(int32 InResourceSeed);

	// Not set for a tile without a rock (nullptr) and for any other resource.
	CHILLFARMGAME_API TOptional<FRockGem> Find(const FTileResource* InResource);

	// Hits to break the rock free with a pickaxe of this level (OreHits).
	CHILLFARMGAME_API int32 GetHits(const FRockGem& InGem, int32 InPickaxeLevel);

	// The craft book's item. It sells per carat, so a stack of them is worth what GemValue says.
	CHILLFARMGAME_API FName GetItemId(int32 InClarity);

	CHILLFARMGAME_API FLinearColor GetColor(int32 InClarity);
}
