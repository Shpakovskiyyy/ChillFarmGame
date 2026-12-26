#pragma once

#include "CoreMinimal.h"
#include "TileFarmSites.h"
#include "TileVillageSites.generated.h"

// Where the villages go: how many a map gets, how their tiles are scored and how far apart they
// stand. Shared by the Villages pass and the tests, so they all agree on what a village place is.
USTRUCT(BlueprintType)
struct CHILLFARMGAME_API FVillageSettings
{
	GENERATED_BODY()

	// A map of this many tiles squared gets one village: NumVillages = max(MinVillages, area / Side^2).
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "32"))
	int32 DensitySide = 512;

	// Fewest villages a map gets, whatever its size.
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "0"))
	int32 MinVillages = 2;

	// Smallest gap between two villages, in tiles: a candidate is skipped when a picked village is
	// closer than this (Euclidean: dx*dx + dy*dy < MinSpacing*MinSpacing).
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "0"))
	int32 MinSpacing = 96;

	// Candidate tiles are tried every this many tiles, as for farm sites.
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "1", ClampMax = "8"))
	int32 CandidateStep = 2;

	// How much each part counts in the score. Only the ratios matter.
	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "0"))
	float RoadWeight = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "0"))
	float WaterWeight = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "0"))
	float FertilityWeight = 0.2f;

	// Water this close to a tile (in tiles) counts fully, at WaterFar or more not at all.
	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "1"))
	int32 WaterNear = 2;

	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "2"))
	int32 WaterFar = 48;

	// Same for the nearest road.
	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "1"))
	int32 RoadNear = 2;

	UPROPERTY(EditAnywhere, Category = "Villages|Score", meta = (ClampMin = "2"))
	int32 RoadFar = 48;

	// One village stands this far from the farm (in tiles, in a straight line), so there is one to walk to on
	// the first day. The others go where the land is best. Without a place in this band there is no such village.
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "0"))
	int32 HomeNear = 48;

	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "0"))
	int32 HomeFar = 144;

	// Level tiles a village needs around its middle, out of the 29 x 29 its buildings may stand on. A place with
	// fewer is taken only when no other is left, so no village ends up without its shops. 0: any place will do.
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "0"))
	int32 MinLevelTiles = 360;

	// Tiles this close to the map edge are never candidates, so a village is never cut in half.
	UPROPERTY(EditAnywhere, Category = "Villages", meta = (ClampMin = "0"))
	int32 EdgeMargin = 8;
};


// Where the villages stand, worked out from the finished map. Nothing here is stored in the tiles or
// in a save: it is derived again from the grid, like weather.
namespace TileVillageSites
{
	// 0..100 from the tile's distances to the nearest road and water tiles and its own fertility
	// (0..100, the tile's scale). Uses the same 1-at-Near / 0-at-Far bands as the farm sites.
	CHILLFARMGAME_API float ScoreTile(int32 InRoadDistance, int32 InWaterDistance, float InFertility,
		const FVillageSettings& InSettings);

	// How many tiles around each of InCentres carry a building of a village there: as far as its buildings may
	// stand, at the height of its middle and outside InExcludeSites.
	CHILLFARMGAME_API TArray<int32> CountLevelTiles(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres,
		TConstArrayView<FTileFarmSite> InExcludeSites = {});

	// The village tiles of the map, best first (the order comes from VillageSites::Pick). Empty when
	// the map has no candidate: no walkable flat land outside the margin, or all of it inside an
	// excluded plot.
	// InExcludeSites: plots whose tiles are never candidates. The Villages pass filters the farm
	// sites to the good ones with FFarmSiteSettings before calling, so this takes no settings.
	// InHome: the farm. The first village is then the best place HomeNear..HomeFar from it that can be walked
	// to from there, and MinSpacing keeps the others away from it.
	// InTown: the middle of the town, which takes the place of that first village.
	CHILLFARMGAME_API TArray<FIntPoint> FindVillages(const FTileGrid& InGrid, const FVillageSettings& InSettings,
		TConstArrayView<FTileFarmSite> InExcludeSites = {}, const TOptional<FTileFarmSite>& InHome = {},
		const TOptional<FIntPoint>& InTown = {});
}
