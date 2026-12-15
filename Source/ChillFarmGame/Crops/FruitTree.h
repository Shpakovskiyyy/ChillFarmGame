#pragma once

#include "CoreMinimal.h"

// A fruit tree as pure state: one night per NextDay, and a Pick takes the fruit. Nothing in the game
// uses it yet; when a tree is wired in, its state lives in a subsystem's TMap<FIntPoint, FFruitTreeState>
// next to the tile map, like crops and neglect counts.
struct FFruitTreeState
{
	int32 Age = 0;
	int32 Fruit = 0;
	int32 DaysSinceFruit = 0;
};

namespace FruitTree
{
	// The age at which a tree starts to bear fruit.
	inline constexpr int32 MatureAge = 28;

	// How many in-season nights between one fruit and the next.
	inline constexpr int32 DaysPerFruit = 3;

	// The most fruit a tree can hold.
	inline constexpr int32 MaxFruit = 3;

	// One night: Age rises first. Below MatureAge nothing else happens. A mature tree out of season
	// loses its fruit and its count of days. A mature tree in season counts a day; on the DaysPerFruit'th
	// it gains one fruit, up to MaxFruit, and the count restarts.
	CHILLFARMGAME_API void NextDay(FFruitTreeState& InOutTree, bool bInSeason);

	// Takes all the fruit, leaving none behind. Returns how much the tree had.
	CHILLFARMGAME_API int32 Pick(FFruitTreeState& InOutTree);
}
