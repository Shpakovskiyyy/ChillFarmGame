#pragma once

#include "CoreMinimal.h"
#include "Generation/TileGenerationPass.h"
#include "RegionData.h"
#include "ETileType.h"
#include "EBiomeType.h"
#include "TileGenerationPasses.generated.h"

struct FTileData;
class UResourceSet;


// Inserted for a regional run only. The runner copies both profiles with the pass.
UCLASS(NotEditInlineNew)
class CHILLFARMGAME_API URegionLayoutPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Regions"); }

	UPROPERTY()
	FRegionSettings Meadow;

	UPROPERTY()
	FRegionSettings Mountains;
};


// Picks a plot from the scored sites before resources reserve the chosen farm.
UCLASS(NotEditInlineNew)
class CHILLFARMGAME_API UMeadowFarmPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Meadow Farm"); }
};


// Leave the meadow open and keep crowns below the tree line.
UCLASS(NotEditInlineNew)
class CHILLFARMGAME_API URegionalTreesPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Regional Trees"); }
};


// Samples the noise fields every later pass reads and marks water. Elevation levels are assigned
// later by the Elevation pass, once biomes are known.
UCLASS(meta = (DisplayName = "Terrain Noise"))
class CHILLFARMGAME_API UTerrainNoisePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Terrain"); }

public:
	// Perlin sampling scale for height and moisture. Smaller values give larger features.
	UPROPERTY(EditAnywhere, Category = "Noise", meta = (ClampMin = "0.0001"))
	float NoiseScale = 0.025f;

	// How strongly the domain warp bends height and moisture shapes.
	UPROPERTY(EditAnywhere, Category = "Noise", meta = (ClampMin = "0"))
	float WarpStrength = 0.1f;

	// Sampling scale of the high frequency detail noise used to break up borders.
	UPROPERTY(EditAnywhere, Category = "Noise", meta = (ClampMin = "0.0001"))
	float DetailNoiseScale = 0.15f;

	// Range of the random offsets derived from the seed. Large enough that two seeds sample unrelated areas.
	UPROPERTY(EditAnywhere, Category = "Noise", meta = (ClampMin = "1"))
	float SeedOffsetRange = 1000.f;

	// Tiles with a height noise at or below this become water.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0", ClampMax = "1"))
	float WaterLevel = 0.3f;

	// How much of a land tile's moisture comes from the distance to the nearest water. 0 keeps the
	// noise only (land beside a lake can be dry).
	UPROPERTY(EditAnywhere, Category = "Moisture", meta = (ClampMin = "0", ClampMax = "1"))
	float WaterMoistureWeight = 0.f;

	// Steps from water over which the wetting fades out: WaterMoistureRange steps or more counts as
	// far away. Only used when WaterMoistureWeight is above 0.
	UPROPERTY(EditAnywhere, Category = "Moisture", meta = (ClampMin = "0"))
	int32 WaterMoistureRange = 10;

};


// Picks a biome for every land tile from height and moisture, and stores the tile's moisture.
UCLASS(meta = (DisplayName = "Biomes"))
class CHILLFARMGAME_API UBiomeAssignmentPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Biomes"); }
	virtual FString GetSetupError(const FTileGenerationContext& Context) const override;
};


// Turns the height noise into elevation levels, per biome: the height above water is multiplied by
// the biome's ElevationScale, cut into levels of LevelStep, capped by the biome's MaxLevel and by
// MaxLevel here, and put on top of BaseLevel. Water from the Terrain pass sits one level below the
// base (the Lakes and Rivers pass may raise it level with its shore), so the ground has room below it
// for water and valleys. Between two biomes the scale and the cap are blended with the same weights that
// choose between the biomes, so elevation changes gradually across a border instead of jumping.
// Without a biome set every land tile uses a scale of 1. The Terraces pass then limits the steps.
UCLASS(meta = (DisplayName = "Elevation"))
class CHILLFARMGAME_API UElevationPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Elevation"); }

public:
	// Highest elevation above the base level anywhere. 0 keeps the world flat.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "16"))
	int32 MaxLevel = 4;

	// The level of plain, low ground. Water sits one level below it, and lakes, rivers and valleys can
	// go down to level 0.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "8"))
	int32 BaseLevel = 2;

	// Height noise span (above water) covered by one level at a biome scale of 1. Smaller values give
	// more, narrower terraces.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0.01", ClampMax = "1"))
	float LevelStep = 0.15f;
};


// Adds water that follows the shape of the land: lakes in basins, and rivers that run downhill.
//
// The height noise is "filled" with a priority flood from the map edge and the existing water: every
// tile gets the lowest height at which water standing on it could run off, and the tile it would run
// off to. A group of tiles filled at least MinLakeDepth above the ground, and at least MinLakeSize big,
// is a basin and becomes a lake, at any height.
// Rivers start on high ground (picked by the seed, apart from each other, as many as RiverDensity asks
// for the map's area; a source whose river would be shorter than MinRiverLength is skipped) and follow the run-off
// directions to a lake, the sea or the map edge. Their surface never rises downstream, so they drop
// where the land does; the Terraces pass then cuts the banks into valley walls. They start one tile wide
// and widen downstream and where rivers join.
// Rivers may cut land in two: crossing them is left to bridges.
//
// Every body of water has a bank height: level with its lowest bank (a flat shore, a beach once the
// Shores pass makes it sand) or one level below it (a small cliff or slope down to the water). Seas from
// the Terrain pass and lakes pick theirs from the seed with FlushShoreChance, keyed by the body's first
// tile so one body's choice does not depend on the others. A river takes the bank height of the lake or
// sea it ends in, so water never steps up where a river ends; one that runs off the map picks its own.
// Water is never above a bank either way.
UCLASS(meta = (DisplayName = "Lakes and Rivers"))
class CHILLFARMGAME_API ULakesAndRiversPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Water"); }

	// How many rivers a map of this many tiles gets.
	int32 GetRiverTarget(int32 InNumTiles) const;

	// Levels between a body of water and its lowest bank: 0 (level with it) or 1, from the seed and the
	// body's key (its first tile's index).
	int32 PickBankDrop(const FTileGenerationContext& Context, int32 InBodyKey) const;

public:
	// Chance that a sea, lake or river sits level with its shore instead of one level below it.
	UPROPERTY(EditAnywhere, Category = "Banks", meta = (ClampMin = "0", ClampMax = "1"))
	float FlushShoreChance = 0.35f;

	// How deep (in height noise, 0..1) a basin must be before it holds a lake.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0.001", ClampMax = "1"))
	float MinLakeDepth = 0.02f;

	// Smallest lake, in tiles. Smaller basins stay dry.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	int32 MinLakeSize = 16;

	// Rivers per 128 x 128 tiles, so a bigger map gets more of them (rounded up: any density gives a
	// small map at least one). Fewer appear when there is not enough high ground.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "0"))
	float RiverDensity = 5.f;

	// A river starts where the height noise is at least this.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "0", ClampMax = "1"))
	float SourceMinHeight = 0.6f;

	// Smallest distance between two river sources, in tiles.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1"))
	int32 MinSourceSpacing = 24;

	// Rivers shorter than this (in tiles, before reaching other water) are not made.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1"))
	int32 MinRiverLength = 12;

	// A river gets one tile wider every this many tiles from its source.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1"))
	int32 WidenEvery = 30;

	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1", ClampMax = "5"))
	int32 MaxRiverWidth = 3;
};


// Chooses the surface type of every land tile with the rule set of its biome.
UCLASS(meta = (DisplayName = "Tile Types"))
class CHILLFARMGAME_API UTileTypePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Tile Types"); }
};


// Cuts elevation into terraces: direct neighbours never differ by more than MaxStep levels, and no
// terrace is smaller than MinTerraceSize tiles: smaller pieces of a level (specks, thin strips) take
// the level of the land around them. Pieces that only water surrounds stay.
// Water is never left above the land beside it: when a bank is cut down, the water beside it comes down
// too, a lake or sea stays flat and a river never rises downstream (the rules the Lakes and Rivers pass
// leaves in the context; see TileAlgorithms::ClampLevelsWithWater).
UCLASS(meta = (DisplayName = "Terraces"))
class CHILLFARMGAME_API ULevelConstraintPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Terraces"); }

public:
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "1", ClampMax = "4"))
	int32 MaxStep = 1;

	// Smallest terrace, in tiles. 1 keeps every piece.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "1", ClampMax = "256"))
	int32 MinTerraceSize = 12;
};


// Turns land next to water into the biome's shore tile.
UCLASS(meta = (DisplayName = "Shores"))
class CHILLFARMGAME_API UShorePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Shores"); }
};


// Replaces isolated land tiles (at most one direct neighbour of the same type) so the map has no
// single-tile specks: with the biome's override for that type when one is set, otherwise with the
// type most of its neighbours have. Never creates or removes water.
UCLASS(meta = (DisplayName = "Tile Smoothing"))
class CHILLFARMGAME_API UTileSmoothingPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Smoothing"); }
};


// Rates how well every tile grows crops:
//   BaseFertility (biome) x SoilFertility (tile type, from the biome set) x a moisture factor.
// Runs last, so shores and smoothed tiles are rated by the type they end up with.
UCLASS(meta = (DisplayName = "Fertility"))
class CHILLFARMGAME_API UFertilityPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Fertility"); }
	virtual FString GetSetupError(const FTileGenerationContext& Context) const override;

public:
	// Moisture factor of a completely dry tile (moisture 0%).
	UPROPERTY(EditAnywhere, Category = "Moisture", meta = (ClampMin = "0"))
	float DryFactor = 0.6f;

	// Moisture factor of a completely wet tile (moisture 100%). Values in between are interpolated.
	UPROPERTY(EditAnywhere, Category = "Moisture", meta = (ClampMin = "0"))
	float WetFactor = 1.2f;
};

// Softens the terraces: where land meets land one level higher, the lower tile can slope up to it
// instead of ending in a cliff. Works on tile corners (see FTileData::Slope): a corner of a low tile is
// raised when one of the tiles around it is land one level higher and a noise field sampled at the
// corner says "soft" there. All tiles around a corner read the same noise, so they agree on its
// height and their surfaces meet. Runs of slope, with edge, inner and outer corner pieces, follow the
// noise; elsewhere cliffs stay.
// A tile that would end up with opposite corners raised (a one-tile valley or a saddle), or with all
// four, stays flat. Water, and tiles something stands on, never slope.
UCLASS(meta = (DisplayName = "Slopes"))
class CHILLFARMGAME_API USlopePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Slopes"); }

public:
	// Perlin sampling scale of the slope noise, per tile. Smaller values give longer runs of slope and of cliff.
	UPROPERTY(EditAnywhere, Category = "Slopes", meta = (ClampMin = "0.0001"))
	float NoiseScale = 0.12f;

	// A corner is soft where the noise (0..1) is below this. 0 keeps every cliff, 1 turns every cliff
	// that can be one into a slope.
	UPROPERTY(EditAnywhere, Category = "Slopes", meta = (ClampMin = "0", ClampMax = "1"))
	float SlopeAmount = 0.5f;

	// Range of the random noise offset derived from the seed.
	UPROPERTY(EditAnywhere, Category = "Slopes", meta = (ClampMin = "1"))
	float SeedOffsetRange = 1000.f;
};

// Joins the terraces so every piece of land can be walked to: finds the walkable areas (see
// TileReachability), starts from the largest one on each island and keeps placing a ramp between a
// reached and an unreached area until no more can be joined. A ramp is an edge slope on a flat lower
// tile, rising to the higher one, with flat ground behind it to walk on from. Land that only water
// separates stays apart.
// Runs after Slopes, so it only cuts into the cliffs that are left, and after Fertility: slopes and
// ramps keep the tile's type, so they do not change how it is rated.
UCLASS(meta = (DisplayName = "Ramps"))
class CHILLFARMGAME_API URampPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Ramps"); }
};


// Lays roads that join the best farm sites to each other and to the map edge, where the world goes on.
//
// Finds the farm sites of the map as it is (see TileFarmSites), takes the best NumConnectedSites of
// them and, best first, joins each one to the roads already laid with the cheapest path (A*). A site
// that no road can reach (another island, the far side of a river) gets its own road to the map edge
// instead, and so does the first site. Roads end next to a plot, never on it.
// A road goes where a character can walk (see TileReachability: up slopes and ramps, not over cliffs
// or water) and stays off the tiles next to water, so shores stay sand. Each step costs the tile
// type's cost times the biome's, more on a slope and on another site's plot, so roads follow easy
// ground and go around farm land.
// Road tiles become ETileType::Road with no fertility; their height and slope do not change.
UCLASS(meta = (DisplayName = "Roads"))
class CHILLFARMGAME_API URoadPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Roads"); }

	// Cost of stepping onto the tile, or a negative value when a road cannot go there.
	float GetStepCost(const FTileData& InTile) const;

public:
	// How many of the best farm sites get a road.
	UPROPERTY(EditAnywhere, Category = "Roads", meta = (ClampMin = "0"))
	int32 NumConnectedSites = 8;

	// Leads a road from the network to the map edge (the way out of the map). Without it, the first site
	// only joins the ones after it.
	UPROPERTY(EditAnywhere, Category = "Roads")
	bool bRoadToMapEdge = true;

	// Cost of a step onto each surface. Types missing here cost 1.
	UPROPERTY(EditAnywhere, Category = "Roads|Cost", meta = (ClampMin = "0.1"))
	TMap<ETileType, float> TypeCost = {
		{ ETileType::Grass, 1.f },
		{ ETileType::Dirt,  1.f },
		{ ETileType::Sand,  2.f },
		{ ETileType::Rock,  4.f },
	};

	// Multiplies the step cost in each biome. Biomes missing here count 1.
	UPROPERTY(EditAnywhere, Category = "Roads|Cost", meta = (ClampMin = "0.1"))
	TMap<EBiomeType, float> BiomeCost = {
		{ EBiomeType::Forest,    1.5f },
		{ EBiomeType::Desert,    1.2f },
		{ EBiomeType::Mountains, 2.5f },
	};

	// Added to a step onto a slope or ramp, so roads climb only where they must.
	UPROPERTY(EditAnywhere, Category = "Roads|Cost", meta = (ClampMin = "0"))
	float SlopeCost = 3.f;

	// Multiplies the cost of a step onto the plot of a farm site that gets no road of its own, so roads go
	// around good land instead of through it.
	UPROPERTY(EditAnywhere, Category = "Roads|Cost", meta = (ClampMin = "1"))
	float SitePlotCostScale = 4.f;
};


// Finds the farm sites of the finished map (TileFarmSites::FindSites with the generator's settings),
// stores them in the context and checks that the map has at least MinGoodSites good ones, so the
// player always has a real choice. Changes no tile. A map that falls short is reported in the log;
// the farm site check test runs this over many seeds.
UCLASS(meta = (DisplayName = "Farm Sites"))
class CHILLFARMGAME_API UFarmSitePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Farm Sites"); }

public:
	// Fewest good sites (score at least the settings' GoodScore) a map should have.
	UPROPERTY(EditAnywhere, Category = "Farm Sites", meta = (ClampMin = "0"))
	int32 MinGoodSites = 8;
};


// Places the resources of the set (trees, rocks, bushes, forage) on the finished map and marks their
// tiles Occupied. Runs after Farm Sites, which it reads.
//
// Types are placed in the set's order. For each one, every tile gets its own chance from the seed, the
// type's id and the tile, times the type's density in the tile's biome and its clump noise; the tiles
// that pass are taken in a random order and kept unless one of the same type stands closer than
// MinSpacing, which spreads them like blue noise. Because the chance is per tile, adding or changing a
// type never moves the others' candidates, only the tiles they lose to earlier types.
//
// Never on water, roads, farmland, slopes, occupied tiles, tiles the type does not allow (surface,
// fertility, moisture, distance to water and roads), cliff tops (when the type avoids them), or the plot
// of a good farm site or the chosen one plus SiteMargin. Last, every kept site that could reach a road
// before must still reach one: for a site that cannot, the path to a road through the fewest blocking
// resources is cleared.
// Without a resource set the pass changes nothing.
// BlueprintType so editor scripts can set its resource set.
UCLASS(BlueprintType, meta = (DisplayName = "Resources"))
class CHILLFARMGAME_API UResourcePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Resources"); }

public:
	UPROPERTY(EditAnywhere, Category = "Resources")
	TObjectPtr<UResourceSet> ResourceSet = nullptr;

	// Free tiles kept around a site's plot, so the farm does not start against a wall of trees.
	UPROPERTY(EditAnywhere, Category = "Farm Sites", meta = (ClampMin = "0", ClampMax = "16"))
	int32 SiteMargin = 1;

	// Keeps every scored site clear, not only the good ones and the chosen one.
	UPROPERTY(EditAnywhere, Category = "Farm Sites")
	bool bKeepAllSitesClear = false;
};
