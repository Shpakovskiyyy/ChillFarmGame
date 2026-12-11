#pragma once

#include "CoreMinimal.h"

// What a crop left on the field has become. Day 0 is the day it became ripe.
enum class ECropRipeness : uint8
{
	Ripe,
	Overripe,
	Rotten,
	Fallen
};

// How many nights each stage lasts. Day 0 is the first ripe day.
struct FCropRipenessWindows
{
	int32 RipeDays = 3;
	int32 OverripeDays = 4;
	int32 RottenDays = 3;
};

// The rules for a crop left unharvested. Pure: they read numbers and return a result, nothing else.
namespace CropRipeness
{
	// Which stage a crop is in, InDaysSinceRipe nights after it ripened. Negative days count as Ripe.
	CHILLFARMGAME_API ECropRipeness GetStage(int32 InDaysSinceRipe, const FCropRipenessWindows& InWindows);

	// What harvesting a crop in this stage gives of its base yield.
	CHILLFARMGAME_API int32 GetHarvestYield(ECropRipeness InStage, int32 InBaseYield);
}
