#pragma once

#include "CoreMinimal.h"
#include "TileData.h"

class FTileGrid;
struct FDecorationLayer;
struct FTileGridLayout;


// The parts of world filling that do not need PCG: what the Tile Points node says about a tile, where
// on a tile's surface a point is, and how decoration is scattered over a tile. Pure functions of the
// tile data, so the same map always gets the same decoration and specs can check it without a world.
namespace WorldFillRules
{
	// Distances to water and roads are looked for only this many tiles away; anything further reads
	// as MaxNeighbourDistance + 1 ("far").
	constexpr int32 MaxNeighbourDistance = 4;
	constexpr int32 FarDistance = MaxNeighbourDistance + 1;

	// What decoration needs to know about one tile.
	struct FTileSample
	{
		FIntPoint Tile = FIntPoint::ZeroValue;
		FTileData Data;

		// Tiles to the nearest water and road, a diagonal neighbour counting as 1. 0 on water or a road
		// itself, FarDistance when none is within MaxNeighbourDistance.
		int32 WaterDistance = FarDistance;
		int32 RoadDistance = FarDistance;
	};

	// One decoration mesh to draw.
	struct FDecorationInstance
	{
		int32 Layer = INDEX_NONE;
		int32 Mesh = INDEX_NONE;
		FTransform Transform;
	};

	// Rings of neighbours (a diagonal step counts as 1) to the nearest tile InIsTarget accepts, up to
	// MaxNeighbourDistance; FarDistance when there is none that close. 0 when the tile itself is one.
	CHILLFARMGAME_API int32 NeighbourDistance(const FTileGrid& InGrid, const FIntPoint& InTile, TFunctionRef<bool(const FTileData&)> InIsTarget);

	CHILLFARMGAME_API FTileSample SampleTile(const FTileGrid& InGrid, const FIntPoint& InTile);

	// The tiles whose centres lie inside the box (X and Y only), clamped to the grid. Min is inclusive
	// and Max exclusive, so two cells that share an edge never both take a tile. Empty when none.
	CHILLFARMGAME_API FIntRect TilesInBox(const FTileGridLayout& InLayout, const FBox& InBox);

	// Height of the tile's surface above its level, in levels, at (InU, InV): 0..1 across the tile from
	// its north-west corner, U along +X and V along +Y. Blends the four corners, which is exact on edge
	// slopes and close on corner slopes (whose meshes fold along a diagonal).
	CHILLFARMGAME_API double SurfaceLevels(const FTileData& InTile, double InU, double InV);

	// World position on the tile's surface at (InU, InV).
	CHILLFARMGAME_API FVector SurfacePoint(const FTileGridLayout& InLayout, const FIntPoint& InTile, const FTileData& InData, double InU, double InV);

	// Whether the layer may grow on the tile at all (before density).
	CHILLFARMGAME_API bool CanGrow(const FDecorationLayer& InLayer, const FTileSample& InSample);

	// The decoration on one tile: per layer that can grow there, the biome's density (thinned by the
	// layer's patch noise) gives how many instances, each at its own spot on the surface, turned,
	// scaled and with a mesh picked, all from a hash of the layer's id and the tile.
	CHILLFARMGAME_API void Scatter(TConstArrayView<FDecorationLayer> InLayers, const FTileGridLayout& InLayout, const FTileSample& InSample,
		TArray<FDecorationInstance>& OutInstances);
}
