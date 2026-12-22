#pragma once

#include "CoreMinimal.h"

// How many eggs a hen lays in a day. Like the weather, it is decided by the day number and the
// hen's happiness only, so nothing is saved and a load gives the same result.
namespace AnimalProduce
{
	// Happiness at or above which a hen lays an egg every day.
	inline constexpr int32 HappyEggMin = 70;

	// Happiness at or above which a hen lays every other day: 1 egg on even days, 0 on odd days.
	inline constexpr int32 AlternateEggMin = 30;

	// Happiness is clamped to 0..100. HappyEggMin or more lays 1 egg every day; AlternateEggMin to
	// one below HappyEggMin lays 1 egg on even days and 0 on odd days; below AlternateEggMin lays 0.
	// A day below 1 lays 0.
	CHILLFARMGAME_API int32 EggsFor(int32 InHappiness, int32 InDay);
}
