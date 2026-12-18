#pragma once

#include "CoreMinimal.h"

// Egg grade and price. A pure rule: weight in grams decides the grade, the grade decides the
// price. Nothing in the game uses it yet.
namespace EggGrade
{
	// The grams at which each grade begins, low to high. Index into PricePerGrade.
	inline constexpr int32 GradeFirstGrams[4] = { 0, 45, 55, 65 };

	// The price of a plain egg per grade, indexed by grade.
	inline constexpr int32 PricePerGrade[4] = { 2, 4, 6, 9 };

	// The grade of an egg weighing InGrams. A negative weight counts as 0 grams.
	CHILLFARMGAME_API int32 Grade(int32 InGrams);

	// The price of an egg weighing InGrams; a golden egg doubles its grade's price.
	// A negative weight counts as 0 grams.
	CHILLFARMGAME_API int32 Price(int32 InGrams, bool bGolden);
}
