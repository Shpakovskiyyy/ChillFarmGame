#pragma once

#include "CoreMinimal.h"

// Crafting from ingredients: a pure rule. Entries for the same item add up, entries with a count of
// 0 or less are ignored, and no needs is always craftable.
struct FCraftIngredient
{
	FName Item;
	int32 Count = 0;
};

namespace Crafting
{
	// Whether InHave covers every ingredient in InNeeds. Changes nothing.
	CHILLFARMGAME_API bool CanCraft(const TMap<FName, int32>& InHave, const TArray<FCraftIngredient>& InNeeds);

	// If CanCraft, removes each ingredient from InOutHave and drops keys that reach 0. If not,
	// InOutHave is untouched. Craft takes everything or nothing.
	CHILLFARMGAME_API bool Craft(TMap<FName, int32>& InOutHave, const TArray<FCraftIngredient>& InNeeds);
}
