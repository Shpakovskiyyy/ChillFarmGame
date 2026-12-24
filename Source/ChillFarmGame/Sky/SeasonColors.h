#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"


// What the grass and the leaves turn to. RGB is a colour of luminance 1: the material multiplies it by how bright the
// plant already is, so the painted light and shade stay. A is how much of it shows, 0..1.
struct FSeasonColors
{
	FLinearColor Grass = FLinearColor::Transparent;
	FLinearColor Leaves = FLinearColor::Transparent;
};


// The season in the grass and the leaves. The land was painted for spring, so spring changes nothing. Over a season's
// last four days the colours move to the next one's (SeasonBlend). Pure and never saved.
namespace SeasonColors
{
	// How bright a linear colour is. SeasonSetup's shader uses the same weights.
	CHILLFARMGAME_API float GetLuminance(const FLinearColor& InColor);

	CHILLFARMGAME_API FSeasonColors Get(EFarmSeason InSeason);

	// InAlpha 0 gives InFrom, 1 gives InTo. A side that does not show at all lends no colour.
	CHILLFARMGAME_API FLinearColor Blend(const FLinearColor& InFrom, const FLinearColor& InTo, float InAlpha);

	// The colours on a day of the game, from 1.
	CHILLFARMGAME_API FSeasonColors GetForDay(int32 InDay);
}
