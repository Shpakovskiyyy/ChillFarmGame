#pragma once

#include "CoreMinimal.h"
#include "TileFarmSites.generated.h"

class FTileGrid;
struct FTileData;
struct FTileGridLayout;


// What makes a good place for the player's farm, and how sites are picked. Shared by the passes that
// lay roads and check the sites, by the Tile Inspector's site view and by the game mode, so they all
// agree on what a site is. The generator owns the one copy a level uses.
USTRUCT(BlueprintType)
struct CHILLFARMGAME_API FFarmSiteSettings
{
	GENERATED_BODY()

	// Side of the square plot a site must hold, in tiles. Every tile of it is flat land on one level.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites", meta = (ClampMin = "2", ClampMax = "128"))
	int32 PlotSize = 16;

	// Smallest gap between two sites, in tiles, so sites are different places and not one plain
	// counted many times.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites", meta = (ClampMin = "0"))
	int32 MinSpacing = 24;

	// Plots are tried every this many tiles. 1 tries every position; 2 is four times faster and moves a
	// site by at most a tile.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites", meta = (ClampMin = "1", ClampMax = "8"))
	int32 CandidateStep = 2;

	// How much each part counts in the score. Only the ratios matter.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "0"))
	float FertilityWeight = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "0"))
	float WaterWeight = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "0"))
	float RoadWeight = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "0"))
	float RoomWeight = 0.1f;

	// Water this close to the plot's edge (in tiles) counts fully, at WaterFar or more not at all.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "1"))
	int32 WaterNear = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "2"))
	int32 WaterFar = 32;

	// Same for the nearest road.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "1"))
	int32 RoadNear = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "2"))
	int32 RoadFar = 64;

	// Room to grow: the flat area around the plot counts fully once it is this many plots big.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "1"))
	float RoomPlots = 4.f;

	// A site with at least this score (0..100) is a good one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farm Sites|Score", meta = (ClampMin = "0", ClampMax = "100"))
	int32 GoodScore = 60;
};


// One place a farm could go: a square plot of flat land on one level, and how good it is.
struct CHILLFARMGAME_API FTileFarmSite
{
	// North-west tile of the plot and its side.
	FIntPoint Min = FIntPoint::ZeroValue;
	int32 Size = 0;
	uint8 Level = 0;

	// 0..100, the weighted parts below.
	int32 Score = 0;

	// Each part of the score, 0..1.
	float FertilityScore = 0.f;
	float WaterScore = 0.f;
	float RoadScore = 0.f;
	float RoomScore = 0.f;

	// Mean fertility of the plot's tiles, 0..100.
	float Fertility = 0.f;

	// Tiles from the plot's edge to the nearest water or road (1 = right next to it). INDEX_NONE when
	// there is none on the map.
	int32 WaterDistance = INDEX_NONE;
	int32 RoadDistance = INDEX_NONE;

	// Tiles in the flat area the plot is part of.
	int32 AreaTiles = 0;

	FIntPoint GetMax() const { return Min + FIntPoint(Size - 1, Size - 1); }
	FIntPoint GetCenter() const { return Min + FIntPoint(Size / 2, Size / 2); }
	bool Contains(const FIntPoint& InTile) const
	{
		return InTile.X >= Min.X && InTile.Y >= Min.Y && InTile.X < Min.X + Size && InTile.Y < Min.Y + Size;
	}
	bool IsGood(const FFarmSiteSettings& InSettings) const { return Score >= InSettings.GoodScore; }
};


// Everything FindSites works out about a map: the sites and the per-tile fields they were scored
// from, which the Inspector shows as overlays.
struct CHILLFARMGAME_API FTileFarmSiteMap
{
	// Best first. No two are closer than MinSpacing.
	TArray<FTileFarmSite> Sites;

	// Per tile: distance to the nearest water / road tile in steps between direct neighbours (0 on
	// the water or road itself). INDEX_NONE when the map has none.
	TArray<int32> WaterDistance;
	TArray<int32> RoadDistance;

	int32 CountGood(const FFarmSiteSettings& InSettings) const;

	// The site whose plot contains the tile, or nullptr.
	const FTileFarmSite* FindSiteAt(const FIntPoint& InTile) const;
};


// Derived data for choosing where the farm goes. Nothing here is stored in the tiles: it is all
// worked out again from the grid whenever it is needed, so it can never go stale.
namespace TileFarmSites
{
	// Breadth-first distance from every tile to the nearest tile where InIsSource is true, through
	// direct neighbours, over any ground. Sources get 0; every tile gets INDEX_NONE when there is no
	// source at all.
	CHILLFARMGAME_API void ComputeDistanceField(const FTileGrid& InGrid, TFunctionRef<bool(const FTileData&)> InIsSource, TArray<int32>& OutDistances);

	// Flat land: walkable, no raised corner (see TileReachability, FTileData::Slope).
	CHILLFARMGAME_API bool IsFlatLand(const FTileData& InTile);

	// Labels flat areas: flat land on one level joined through direct neighbours. Tiles outside any
	// get INDEX_NONE. Areas are numbered in grid order. Returns the number of areas; OutAreaSizes gets
	// the tiles in each.
	CHILLFARMGAME_API int32 ComputeFlatAreas(const FTileGrid& InGrid, TArray<int32>& OutAreas, TArray<int32>* OutAreaSizes = nullptr);

	// For every tile, the side of the largest square of one flat area whose south-east corner it is
	// (0 outside flat areas). A plot of side N fits with its south-east corner on any tile with N or more.
	CHILLFARMGAME_API void ComputeFlatSquares(const FTileGridLayout& InLayout, TConstArrayView<int32> InAreas, TArray<int32>& OutSquares);

	// Scores every plot of InSettings.PlotSize that fits on flat land and keeps the best ones that are
	// at least MinSpacing apart, best first. Deterministic: ties go to the plot found first in grid order.
	CHILLFARMGAME_API FTileFarmSiteMap FindSites(const FTileGrid& InGrid, const FFarmSiteSettings& InSettings);

	// 1 at or below Near, 0 at Far or more (or INDEX_NONE), straight in between.
	CHILLFARMGAME_API float DistanceScore(int32 InDistance, int32 InNear, int32 InFar);
}
