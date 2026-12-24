#pragma once

#include "CoreMinimal.h"


// What the morning summary says about the fields. Pure.
struct FFieldNews
{
	// Crops last night's storm hit.
	int32 StormHits = 0;
	// Crops with pests on them this morning.
	int32 Pests = 0;
	// Crops waiting for a harvest that gets worse, or that are lost already.
	int32 Overripe = 0;
	int32 Rotten = 0;
	// Giant crops that formed this night.
	int32 Giants = 0;
	// Hot days in a row, today included.
	int32 HotDays = 0;

	CHILLFARMGAME_API TArray<FText> GetLines() const;
};
