#pragma once

#include "CoreMinimal.h"
#include "ETileType.h"
#include "RegionRules.h"
#include "TileGridLayout.h"
#include "TileTerrain.generated.h"

class FTileGrid;
struct FTileData;


// The shape of the smooth terrain (Project Settings > Game > Terrain, see UTerrainSettings).
//
// The tiles stay the gameplay grid: whole levels, flat tops, slopes between corners. The terrain is
// drawn as one heightfield over them, sampled Subdivisions times per tile. Its outlines follow smooth
// curves instead of the tile squares, while the tops of the levels stay flat, so a row of tiles
// stepping diagonally reads as one rounded bank and everything placed on a tile still stands on it.
USTRUCT()
struct CHILLFARMGAME_API FTileTerrainShape
{
	GENERATED_BODY()

	// Height samples per tile edge. More gives rounder banks and costs Subdivisions^2 vertices per tile.
	UPROPERTY(Config, EditAnywhere, Category = "Shape", meta = (ClampMin = "1", ClampMax = "8"))
	int32 Subdivisions = 4;

	// How far each level's outline is blurred before it is made flat again, in tiles (the blur's
	// standard deviation). It decides how round the outlines are: about 0.35 turns tile stairs into smooth
	// curves; much more starts to eat single tiles. 0 keeps the tile squares and vertical steps.
	UPROPERTY(Config, EditAnywhere, Category = "Shape", meta = (ClampMin = "0", ClampMax = "0.6"))
	float Softness = 0.35f;

	// How gently a bank rolls from one level to the next, 0 to 0.5. 0 is a sharp drop along the
	// outline, 0.5 rolls over the whole blur and leaves the least flat top.
	UPROPERTY(Config, EditAnywhere, Category = "Shape", meta = (ClampMin = "0", ClampMax = "0.5"))
	float BankRoundness = 0.3f;

	// How far outlines wander from the tile edges, in tiles, so straight rows of tiles read as natural
	// edges. Kept small: the tile under the cursor must still look like the one you click.
	UPROPERTY(Config, EditAnywhere, Category = "Shape", meta = (ClampMin = "0", ClampMax = "0.3"))
	float EdgeWobble = 0.1f;

	// Size of the wobble's waves, in tiles.
	UPROPERTY(Config, EditAnywhere, Category = "Shape", meta = (ClampMin = "0.5"))
	float WobbleScale = 2.5f;

	// How far a ramp (a slope tile raised along one edge) widens into the flat tiles on either side of
	// it, in tiles. The rounding of the banks beside a ramp eats into it, and a one-tile ramp would be
	// left too narrow to walk up; the flare gives that width back. Tile middles are never touched (below 0.5).
	UPROPERTY(Config, EditAnywhere, Category = "Shape", meta = (ClampMin = "0", ClampMax = "0.45"))
	float RampFlare = 0.4f;

	// How far the ground under water lies below the water tile's level, in levels.
	UPROPERTY(Config, EditAnywhere, Category = "Water", meta = (ClampMin = "0.5", ClampMax = "2"))
	float WaterBedDepth = 1.f;

	// How far the water's surface lies below the water tile's level, in levels, so it never fights
	// with flat ground at the same level where it runs under the shore.
	UPROPERTY(Config, EditAnywhere, Category = "Water", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float WaterSurfaceDrop = 0.1f;

	// How soft the borders between tile types are, 0 to 1. 0 is a hard edge, which shows the mesh's
	// steps; 0.25 blends over about a quarter of a tile; 1 smears the types into each other.
	UPROPERTY(Config, EditAnywhere, Category = "Colour", meta = (ClampMin = "0", ClampMax = "1"))
	float ColorSoftness = 0.25f;

	// Ground steeper than CliffAngleStart (degrees) starts to take the cliff colour, fully from CliffAngleEnd.
	UPROPERTY(Config, EditAnywhere, Category = "Colour", meta = (ClampMin = "0", ClampMax = "90"))
	float CliffAngleStart = 40.f;

	UPROPERTY(Config, EditAnywhere, Category = "Colour", meta = (ClampMin = "0", ClampMax = "90"))
	float CliffAngleEnd = 55.f;
};


// The colours the terrain is painted with, per vertex. Taken from the tile materials by the visual grid.
struct FTileTerrainPalette
{
	bool bRegions = false;
	TSharedPtr<const RegionRules::FLayout> Regions;
	const RegionRules::FLayout& GetLayout() const;
	FLinearColor Types[static_cast<int32>(ETileType::ETileType_MAX)];
	FLinearColor WateredTypes[static_cast<int32>(ETileType::ETileType_MAX)];

	// Steep ground and the sides of the map.
	FLinearColor Cliff = FLinearColor(0.3f, 0.18f, 0.1f);

	// Ground under water.
	FLinearColor WaterBed = FLinearColor(0.5f, 0.4f, 0.2f);

	FTileTerrainPalette()
	{
		for (FLinearColor& Color : Types) Color = FLinearColor::Gray;
		for (FLinearColor& Color : WateredTypes) Color = FLinearColor::Gray;
	}
};


// One mesh section of a chunk, ready for a procedural mesh.
struct FTileTerrainMesh
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;

	// World XY in tiles, for textures that should run across tiles.
	TArray<FVector2D> UV0;

	// Ground: the puddles (TilePuddles), x how much water the tile holds, y its dry sides as a whole
	// number. Water: x how deep the water is over the ground in levels (negative where the ground is
	// above it), y the distance to the nearest bank in tiles (FTileWaterBankField).
	TArray<FVector2D> UV1;

	TArray<FLinearColor> Colors;
	TArray<int32> Triangles;

	FBox Bounds = FBox(ForceInit);

	static inline constexpr int32 IndicesPerTriangle = 3;
	int32 NumTriangles() const { return Triangles.Num() / IndicesPerTriangle; }
};


// The smooth terrain over the tile grid. Pure: grid and shape in, heights and meshes out, so the
// mesh, the decoration placement and the specs all see the same ground.
//
// How a height comes about, at a sample point (Subdivisions points per tile edge):
// 1. The point is moved a little by low-frequency noise (EdgeWobble), so outlines meander.
// 2. The sharp height there is the tile's level, along the slope between its corners for a slope,
//    WaterBedDepth below the tile's level for water. Averaged over a small square around the point,
//    so a point right on a tile edge gets the mean of both sides. Slope tiles also count as 1 in a
//    second field, the ramp field, everything else as 0. The edge of a flat tile beside a ramp takes
//    the ramp's surface (RampFlare), so a ramp is wider than its tile.
// 3. Terracing, level by level: for each whole level N, the share of ground at or above N is blurred
//    (Softness) and pulled back to 0 or 1, except around its half-way line, where it rolls over
//    (BankRoundness). The height is the sum of these shares. So the tops of the levels are flat again,
//    and every bank runs along a smooth curve around its tiles' outline; a drop of several levels is one
//    steep bank. The blur and the order it sums in do not depend on the window, so a sample gets the
//    same value in every chunk that reads it.
// 4. Slopes: the ramp field is blurred too, and where it is high the plainly blurred height is kept
//    instead, so slopes stay walkable slopes.
// Levels are in units of FTileGridLayout::LevelHeight, sample coordinates count samples from the
// grid's origin (sample (S * X, S * Y) is the outer corner of tile (X, Y)).
//
// Water is a second mesh WaterSurfaceDrop below each water tile's level. It reaches about a
// tile past the water under the shore, so the shoreline is wherever the terrain rises out of it.
namespace TileTerrain
{
	inline constexpr int32 MaxTerrainSubdivisions = 8;
	inline constexpr int32 IndicesPerTerrainQuad = 6;
	inline constexpr float DefaultWaterBankDistanceTiles = 4.f;

	// Shared by the detailed sheet and the distant triangles along its shore.
	TOptional<int32> WaterLevelAt(const FTileGrid& InGrid, const FVector2D& InPoint);

	// The water's surface at a point, in levels, over ground at InGroundLevel; InWaterLevel is
	// WaterLevelAt there. It steps down like the ground does, but over the water tiles alone, so a stream
	// on a slope stays in one piece and as wide as on the flat. OutDepth is the depth M_Water colours it
	// by. Shared by the detailed and the distant mesh.
	CHILLFARMGAME_API double WaterSurfaceAt(const FTileGrid& InGrid, const FTileTerrainShape& InShape,
		const FVector2D& InPoint, int32 InWaterLevel, double InGroundLevel, double& OutDepth);

	// Snow collects above the snow line, with exposed rock on the steepest faces.
	CHILLFARMGAME_API float SnowCover(const RegionRules::FLayout& Layout, const RegionRules::FTileBlend& Pair,
		const FVector2D& InPoint, double InLevel, double InNormalZ);

	// Shared by the detailed mesh and the distant mesh. Cache the slope limits for a whole patch.
	struct CHILLFARMGAME_API FGroundPaint
	{
		FGroundPaint(const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette);
		FLinearColor Sample(const FTileGrid& Grid, const FVector2D& Point, double Level, FVector& Normal) const;

	private:
		const FTileTerrainShape& Shape;
		const FTileTerrainPalette& Palette;
		const RegionRules::FLayout& Layout;
		double CliffStart;
		double CliffEnd;
	};

	// The sharp level (steps 1 and 2) at a point given in tiles from the grid origin.
	CHILLFARMGAME_API double GetSharpLevel(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint);

	// Final levels of the samples in [InMin, InMax] (both included), row by row.
	CHILLFARMGAME_API void ComputeLevels(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntPoint& InMin, const FIntPoint& InMax, TArray<double>& OutLevels);

	// World Z of the terrain at a world XY, on the same triangles the mesh draws.
	CHILLFARMGAME_API double GetSurfaceZ(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InWorldXY);

	// The terrain's heights over some tiles, worked out once for the many points that stand on them.
	// GetSurfaceZ blurs the terrain anew for every point.
	class CHILLFARMGAME_API FSurfacePatch
	{
	public:
		FSurfacePatch() = default;
		FSurfacePatch(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntRect& InTiles);

	public:
		bool Contains(const FIntPoint& InTile) const { return Tiles.Contains(InTile); }

		// The same as GetSurfaceZ. The point must be on one of the patch's tiles.
		double GetZ(const FVector2D& InWorldXY) const;

	private:
		FTileGridLayout Layout;
		FIntRect Tiles = FIntRect(0, 0, 0, 0);
		int32 Subdivisions = 1;
		TArray<double> Levels;
	};

	// The tile whose type colours the ground at a point given in tiles: the type that weighs most
	// around the wobbled point, the tiles' weights rounding their squares off (see GatherColorKeys).
	// Returns the tile of that type that weighs most there.
	CHILLFARMGAME_API FIntPoint GetColorTile(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint);

	// How many tiles past a chunk BuildChunk reads at most, for a copy of just the tiles it needs.
	CHILLFARMGAME_API int32 GetChunkMargin(const FTileTerrainShape& InShape, float InWaterBankMaxDistance);

	// The ground of the tiles in [InFirst, InEnd), with skirts down to level 0 along the map's edges,
	// and the water over and around them. The water's bank distances are read up to InWaterBankMaxDistance
	// tiles past the chunk.
	CHILLFARMGAME_API void BuildChunk(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette,
		const FIntPoint& InFirst, const FIntPoint& InEnd, FTileTerrainMesh& OutGround, FTileTerrainMesh& OutWater,
		float InWaterBankMaxDistance = DefaultWaterBankDistanceTiles);
}
