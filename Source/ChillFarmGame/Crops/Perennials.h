#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// Rules for fruit trees and bushes that live for years: they mature after enough days and then
// fruit on a rhythm, only in their season. Pure functions over numbers, no world access.
namespace Perennials
{
	// What one perennial plant is like. Tunable per species; plain data, not reflected.
	struct FPerennialDef
	{
		int32 DaysToMature = 56;
		EFarmSeason FruitSeason = EFarmSeason::Autumn;
		int32 DaysPerFruit = 7;
		int32 MaxFruit = 3;
	};

	// A plant is mature once its age in days reaches DaysToMature.
	CHILLFARMGAME_API bool IsMature(int32 InAgeDays, const FPerennialDef& InDef);

	// The fruit count after one night. Outside the fruit season the plant holds 0. In season a
	// mature plant gains 1 fruit when InDayOfSeason is a multiple of DaysPerFruit (a value below 1
	// counts as 1), capped at MaxFruit. An immature plant always has 0.
	CHILLFARMGAME_API int32 AfterNight(int32 InFruit, int32 InAgeDays, int32 InDayOfSeason, EFarmSeason InSeason, const FPerennialDef& InDef);
}
