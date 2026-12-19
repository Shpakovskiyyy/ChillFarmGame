#pragma once

#include "CoreMinimal.h"

// Energy a meal gives the farmer. A pure rule: the caller holds the ingredients and says whether
// the meal was cooked, and gets the energy back. Nothing is stored or saved here.
namespace MealEnergy
{
	// Energy one ingredient is worth before cooking.
	inline constexpr int32 EnergyPerIngredient = 10;

	// Most ingredients a meal can use; the count is clamped to 0..MaxIngredients.
	inline constexpr int32 MaxIngredients = 5;

	// Energy for a meal: EnergyPerIngredient for each ingredient, the count clamped to
	// 0..MaxIngredients, doubled when the meal was cooked.
	CHILLFARMGAME_API int32 Energy(int32 InIngredients, bool bCooked);
}
