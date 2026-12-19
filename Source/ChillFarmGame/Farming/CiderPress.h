#pragma once

#include "CoreMinimal.h"

// How much cider one press run makes. A pure rule: it only counts apples, it does not know the
// player or the game. Negative apples count as none.
namespace CiderPress
{
	// Apples needed for one bottle.
	inline constexpr int32 ApplesPerBottle = 5;

	// Most bottles one press run fills.
	inline constexpr int32 MaxBottles = 8;

	// Bottles the press fills from InApples: one per ApplesPerBottle, capped at MaxBottles.
	CHILLFARMGAME_API int32 Bottles(int32 InApples);

	// The apples the press did not use: what is left of InApples after Bottles was taken.
	CHILLFARMGAME_API int32 ApplesLeft(int32 InApples);
}
