#pragma once

#include "CoreMinimal.h"
#include "Generation/TileGenerationPass.h"
#include "RegionData.h"
#include "ETileType.h"
#include "EBiomeType.h"
#include "TileVillageSites.h"
#include "TileGenerationPasses.generated.h"

struct FTileData;
class UResourceSet;


// Inserted for a regional run only. The runner copies the profiles with the pass.
UCLASS(NotEditInlineNew)
class CHILLFARMGAME_API URegionLayoutPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Regions"); }

	UPROPERTY()
	TArray<FRegionSettings> Profiles;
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

	UPROPERTY(EditAnywhere, Category = "Noise")
	FRegionReliefSettings ReliefSettings;

	// In profiles with an open sea, tiles at or below this noise level become water.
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
	// Weight at which a neighbouring profile's lower ceiling takes full effect.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0.01", ClampMax = "1"))
	float FullCapWeight = 0.28f;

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
// is a candidate basin. Profiles can reserve the largest and space the smaller ponds apart.
// Rivers start on high ground (picked by the seed, apart from each other, as many as RiverDensity asks
// for the map's area; a source whose river would be shorter than MinRiverLength is skipped) and follow the run-off
// directions to a lake, the sea or the map edge. Their surface never rises downstream, so they drop
// where the land does; the Terraces pass then cuts the banks into valley walls. They start one tile wide
// and widen downstream and where rivers join.
// Profiles can require connected land and give the longest rivers first choice of valleys.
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

	// Low water must already be known for land moisture, biome assignment and elevation.
	static void MarkSea(FTileGenerationContext& Context);

	// How many rivers a map of this many tiles gets.
	int32 GetRiverTarget(int32 InNumTiles) const;

	// Levels between a body of water and its lowest bank: 0 (level with it) or 1, from the seed and the
	// body's key (its first tile's index).
	int32 PickBankDrop(const FTileGenerationContext& Context, int32 InBodyKey) const;

public:
	// Chance that a sea, lake or river sits level with its shore instead of one level below it.
	UPROPERTY(EditAnywhere, Category = "Banks", meta = (ClampMin = "0", ClampMax = "1"))
	float FlushShoreChance = 0.35f;

	// Extra cost for continuing straight across a flat, in multiples of the minimum rise.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "0"))
	float StraightCost = 0.5f;

	// Variation in flow cost across filled flats, in multiples of the minimum rise.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "0"))
	float FlatRoughness = 16.f;

	// How deep (in height noise, 0..1) a basin must be before it holds a lake.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0.001", ClampMax = "1"))
	float MinLakeDepth = 0.02f;

	// Smallest lake, in tiles. Smaller basins stay dry.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	int32 MinLakeSize = 16;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	int32 MinLargeLakeSize = 3000;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	int32 MaxLargeLakeSize = 15000;

	// Radius of the hollow around a low point, varied by basin area.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	float MinLakeRadius = 40.f;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	float MaxLakeRadius = 58.f;

	// Stretch along the basin's principal axis, keeping the same target area.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	float LakeStretch = 1.24f;

	// Long valley lakes follow a winding channel instead of a single bend.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1"))
	float ValleyLakeStretch = 1.78f;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "1", ClampMax = "2"))
	float ValleyLakeBends = 1.5f;

	// Broad lakes have several bays separated by connected peninsulas.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "3", ClampMax = "5"))
	int32 LakeBayCount = 3;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0", ClampMax = "0.5"))
	float LakeBayDepth = 0.40f;

	// Angular shift in radians, crowding the bays on one bank and opening out the other.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0", ClampMax = "0.5"))
	float LakeBaySkew = 0.27f;

	// Bend the centre line by this fraction of the short radius.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0", ClampMax = "0.6"))
	float LakeBend = 0.46f;

	// Move width out of the middle into the two arms, then favour one arm over the other.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0", ClampMax = "0.3"))
	float LakeWaist = 0.18f;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0", ClampMax = "0.25"))
	float LakeAsymmetry = 0.14f;

	// Broad coves in map space. The warp is measured in lake radii.
	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0"))
	float ShoreFrequency = 1.65f;

	UPROPERTY(EditAnywhere, Category = "Lakes", meta = (ClampMin = "0"))
	float ShoreRoughness = 0.14f;

	// Width of the graded bank in tiles and the run for each level of rise.
	UPROPERTY(EditAnywhere, Category = "Banks", meta = (ClampMin = "0"))
	int32 LakeBankWidth = 6;

	UPROPERTY(EditAnywhere, Category = "Banks", meta = (ClampMin = "1"))
	int32 LakeBankRun = 2;

	// Main rivers per million tiles of catchment with a minimum stream length.
	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "0"))
	float MainRiverDensity = 0.9f;

	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1"))
	int32 MinMainRiverLength = 900;

	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1", ClampMax = "5"))
	int32 MaxMainRiverWidth = 5;

	UPROPERTY(EditAnywhere, Category = "Rivers", meta = (ClampMin = "1", ClampMax = "5"))
	int32 MaxStreamWidth = 2;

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
//
// Each road lays a band MainRoadWidth tiles wide across its path (clamped 1..3): every path tile
// becomes a square of that width (see RoadWidth::Widen). A widened tile only becomes a road where
// the path could go — the cost rules and a step link to the band — so the water and cliff promises
// hold, and a road beside water or a drop stays as wide as the land allows.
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

	// How many tiles wide a road band is: 1 is the single-file path, 2 and 3 give a shoulder.
	// Clamped 1..3 when edited; RoadWidth::Widen clamps again defensively.
	UPROPERTY(EditAnywhere, Category = "Roads", meta = (ClampMin = "1", ClampMax = "3"))
	int32 MainRoadWidth = 2;

	// Leads a road from the network to the map edge (the way out of the map). Without it, the first site
	// only joins the ones after it.
	UPROPERTY(EditAnywhere, Category = "Roads")
	bool bRoadToMapEdge = true;

	static inline constexpr float DefaultSandStepCost = 2.f;
	static inline constexpr float DefaultRockStepCost = 4.f;
	static inline constexpr float DefaultForestStepMultiplier = 1.5f;
	static inline constexpr float DefaultDesertStepMultiplier = 1.2f;
	static inline constexpr float DefaultMountainsStepMultiplier = 2.5f;

	// Cost of a step onto each surface. Types missing here cost 1.
	UPROPERTY(EditAnywhere, Category = "Roads|Cost", meta = (ClampMin = "0.1"))
	TMap<ETileType, float> TypeCost = {
		{ ETileType::Grass, 1.f },
		{ ETileType::Dirt,  1.f },
		{ ETileType::Sand,  DefaultSandStepCost },
		{ ETileType::Rock,  DefaultRockStepCost },
	};

	// Multiplies the step cost in each biome. Biomes missing here count 1.
	UPROPERTY(EditAnywhere, Category = "Roads|Cost", meta = (ClampMin = "0.1"))
	TMap<EBiomeType, float> BiomeCost = {
		{ EBiomeType::Forest,    DefaultForestStepMultiplier },
		{ EBiomeType::Desert,    DefaultDesertStepMultiplier },
		{ EBiomeType::Mountains, DefaultMountainsStepMultiplier },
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
	UPROPERTY(EditAnywhere, Category = "Farm Sites", meta = (ClampMin = "0", ClampMax = "1"))
	float MinFarmWeight = 0.9f;

	// Fewest good sites (score at least the settings' GoodScore) a map should have.
	UPROPERTY(EditAnywhere, Category = "Farm Sites", meta = (ClampMin = "0"))
	int32 MinGoodSites = 8;
};


// Places villages on the finished map: flat land near roads and water, apart from each other and from
// the plots of the player's farm and the good farm sites. Scores the candidate tiles (TileVillageSites::FindVillages) and picks
// them with VillageSites::Pick. Runs after Farm Sites, which it reads. The villages go into the context, best
// first, and are derived again from the seed on every load.
//
// In a world with regions a town takes the place of the village near the farm (TownSite, TownLayout). It is the only
// one whose ground this pass paints: streets and square as road, front paths and gardens as dirt.
UCLASS(meta = (DisplayName = "Villages"))
class CHILLFARMGAME_API UVillagePass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Villages"); }

public:
	UPROPERTY(EditAnywhere, Category = "Villages")
	FVillageSettings Settings;

	UPROPERTY(EditAnywhere, Category = "Villages")
	bool bTown = true;
};


// Joins the villages to the farm by road. Runs after Villages, whose picks depend on the main roads, and
// before Resources, which keep off roads. The farm is FTileGenerationContext::FindHomePlot; when no road
// passes it, it gets one first. Each village then gets the cheapest road
// from its centre to the farm's network (the first one, near the farm, all the way to the plot), under the ground rules of the Roads pass: never next to water,
// (with a town, that road runs from the end of its main street, and no road crosses its buildings and gardens)
// never through a good farm plot. The centre tile itself stays free for the well. The buildings are laid
// out later (UVillageSubsystem::BuildPlan) and go around the road.
UCLASS(meta = (DisplayName = "Village Roads"))
class CHILLFARMGAME_API UVillageRoadPass : public UTileGenerationPass
{
	GENERATED_BODY()

public:
	virtual void Execute(FTileGenerationContext& Context) const override;
	virtual FName GetStepName() const override { return TEXT("Village Roads"); }

public:
	// How many tiles wide the roads are, clamped 1..3 like the main ones.
	UPROPERTY(EditAnywhere, Category = "Roads", meta = (ClampMin = "1", ClampMax = "3"))
	int32 Width = 2;

	// Cost of a step along a road that is already there. Open grass costs 1.
	UPROPERTY(EditAnywhere, Category = "Roads", meta = (ClampMin = "0.1"))
	float ExistingRoadCost = 0.5f;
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

	// Regional tree density at or below this leaves a region without trees.
	UPROPERTY(EditAnywhere, Category = "Regions", meta = (ClampMin = "0", ClampMax = "0.99"))
	float ForestEdge = 0.1f;

private:
	// Removes the trees the region does not grow, after spacing and road access are settled.
	void ThinTrees(FTileGenerationContext& Context) const;
};
