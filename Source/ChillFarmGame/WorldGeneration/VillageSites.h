#pragma once

#include "CoreMinimal.h"

// Where the village could stand: the best-scored tiles, kept far apart. A pure rule over a scored
// list; it reads nothing from the world and changes nothing.
namespace VillageSites
{
	struct FVillageCandidate
	{
		FIntPoint Tile;
		float Score = 0.f;
	};

	// Pick the village sites from scored candidates, highest score first (ties by smaller Y, then
	// smaller X). A candidate is skipped when a picked site is closer than InMinSpacing tiles;
	// candidates with a score of 0 or less are never picked. Stops at InCount sites, so InCount 0
	// gives an empty list and more than fits gives every candidate with a positive score.
	CHILLFARMGAME_API TArray<FIntPoint> Pick(TConstArrayView<FVillageCandidate> InCandidates, int32 InCount, int32 InMinSpacing);
}
