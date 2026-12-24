#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "EBiomeType.h"
#include "RegionData.generated.h"


class UMaterialInterface;
class UStaticMesh;


// Indices into the generation profiles. These ids never go into the saved tiles.
UENUM()
enum class ERegionId : uint8
{
	Meadow,
	Mountains,
	Autumn,
	Badlands,
	Count UMETA(Hidden)
};


// One material drawn as others inside a region: foliage, rocks and ground cover keep their
// meshes and change their colour. Each instance keeps one of the choices for good.
USTRUCT()
struct CHILLFARMGAME_API FRegionMaterialSwap
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look")
	TSoftObjectPtr<UMaterialInterface> From;

	UPROPERTY(EditAnywhere, Category = "Look")
	TArray<TSoftObjectPtr<UMaterialInterface>> To;
};


// Natural surfaces only. Roads, tilled soil and the water bed keep their material colours.
USTRUCT()
struct CHILLFARMGAME_API FRegionTerrainSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Colour")
	bool bOverrideNaturalColors = false;

	// Banks that rise no more than this many levels keep their grass; taller faces show rock.
	// Zero paints every steep bank as cliff.
	UPROPERTY(EditAnywhere, Category = "Colour", meta = (ClampMin = "0"))
	float GrassyLedgeLevels = 0.f;

	// How strongly dirt and sand show against the grass, 1 = in their own colour.
	float PatchContrast = 1.f;
	// The colour softness between grass, dirt, sand and rock; 0 = the terrain's own (FTileTerrainShape).
	float PatchSoftness = 0.f;

	UPROPERTY(EditAnywhere, Category = "Colour")
	FLinearColor Grass = FLinearColor(0.69f, 0.28f, 0.045f);

	UPROPERTY(EditAnywhere, Category = "Colour")
	FLinearColor Dirt = FLinearColor(0.56f, 0.19f, 0.043f);

	UPROPERTY(EditAnywhere, Category = "Colour")
	FLinearColor Sand = FLinearColor(0.78f, 0.42f, 0.105f);

	UPROPERTY(EditAnywhere, Category = "Colour")
	FLinearColor Rock = FLinearColor(0.215f, 0.17f, 0.143f);

	UPROPERTY(EditAnywhere, Category = "Colour")
	FLinearColor Cliff = FLinearColor(0.176f, 0.138f, 0.119f);

	// Zero leaves the rock unbanded.
	UPROPERTY(EditAnywhere, Category = "Colour", meta = (ClampMin = "0"))
	float BandPeriodLevels = 0.f;

	UPROPERTY(EditAnywhere, Category = "Colour")
	FLinearColor RockBand = FLinearColor(0.78f, 0.225f, 0.062f);

	// Fade from the local ground into the pine belt, then bare rock at the tree line.
	UPROPERTY(EditAnywhere, Category = "Alpine")
	bool bPineBelt = false;

	UPROPERTY(EditAnywhere, Category = "Alpine")
	FLinearColor PineTint = FLinearColor(0.18f, 0.36f, 0.49f);

	UPROPERTY(EditAnywhere, Category = "Alpine")
	FLinearColor FaceTint = FLinearColor(0.32f, 0.43f, 0.61f);

	UPROPERTY(EditAnywhere, Category = "Alpine")
	float PineStartLevel = 3.f;

	UPROPERTY(EditAnywhere, Category = "Alpine")
	float PineFullLevel = 8.f;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0", ClampMax = "1"))
	float PineCover = 0.92f;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0"))
	float TreeLineFadeLevels = 8.f;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0"))
	float TreeLineNoiseLevels = 6.f;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0", ClampMax = "1"))
	double RockBlendStartNormalZ = 0.38;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0", ClampMax = "1"))
	double RockBlendFullNormalZ = 0.94;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0"))
	double TreeLineNoiseFrequencyPerTile = 0.06;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0", ClampMax = "1"))
	double BareRockFullNormalZ = 0.48;

	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = "0", ClampMax = "1"))
	double BareRockFadeEndNormalZ = 0.83;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double SnowDriftBiasLevels = 6.0;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double BroadDriftAmplitudeLevels = 8.0;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double BroadDriftFrequencyPerTile = 0.045;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double FineDriftAmplitudeLevels = 4.0;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double FineDriftFrequencyPerTile = 0.17;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double SteepSnowLineRiseLevels = 10.0;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0"))
	double SnowFadeLevels = 2.0;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0", ClampMax = "1"))
	double SnowStartNormalZ = 0.28;

	UPROPERTY(EditAnywhere, Category = "Snow", meta = (ClampMin = "0", ClampMax = "1"))
	double SnowFullNormalZ = 0.66;
};


// A value copy travels with the passes, so the worker never reads an editable region asset.
// One rock a region draws, and how often: away from water, and within a few tiles of it.
USTRUCT()
struct CHILLFARMGAME_API FRegionRock
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look")
	TSoftObjectPtr<UStaticMesh> Mesh;

	// Empty keeps the mesh's own.
	UPROPERTY(EditAnywhere, Category = "Look")
	TSoftObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0"))
	float Weight = 0.f;

	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0"))
	float WaterWeight = 0.f;

	// For rocks that carry snow: only on tiles at or above the region's snow line.
	UPROPERTY(EditAnywhere, Category = "Look")
	bool bOnlyAboveSnowLine = false;
};


USTRUCT()
struct CHILLFARMGAME_API FRegionSettings
{
	GENERATED_BODY()

	// The neutral profile inherits biome selection and elevation from the biome set.
	bool bUseBiomeSettings = false;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "10"))
	float BaseLevel = 1.f;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0"))
	float HeightScale = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "1", ClampMax = "253"))
	int32 MaxLevel = 3;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0"))
	float ReliefAmount = 0.f;

	// Warped canyon network. Spacing and floor width in tiles, highest tier in levels.
	UPROPERTY(EditAnywhere, Category = "Mesas")
	bool bMesas = false;

	UPROPERTY(EditAnywhere, Category = "Mesas", meta = (ClampMin = "1"))
	float MesaSpacing = 118.f;

	UPROPERTY(EditAnywhere, Category = "Mesas", meta = (ClampMin = "1"))
	float CanyonWidth = 16.f;

	UPROPERTY(EditAnywhere, Category = "Mesas", meta = (ClampMin = "1"))
	float MesaHeight = 20.f;

	// Rounded hills with harder beds every few levels. Zero amount keeps
	// ordinary height noise, including across a junction with two other profiles.
	UPROPERTY(EditAnywhere, Category = "Hills", meta = (ClampMin = "0", ClampMax = "1"))
	float HillAmount = 0.f;

	UPROPERTY(EditAnywhere, Category = "Hills", meta = (ClampMin = "1"))
	float HillScale = 85.f;

	UPROPERTY(EditAnywhere, Category = "Hills", meta = (ClampMin = "1"))
	float HillHeight = 14.f;

	UPROPERTY(EditAnywhere, Category = "Hills", meta = (ClampMin = "1"))
	float ShelfHeight = 2.5f;

	// Zero inherits the Terraces pass setting.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "3"))
	int32 MaxLedgeStep = 1;

	// Fall in noise units across the map, with an extra fall per unit of relief in the foothills.
	UPROPERTY(EditAnywhere, Category = "Elevation")
	float Tilt = 0.08f;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0"))
	float DetailAmount = 0.38f;

	// Multiplier of sources per unit area. A dry region also excludes lakes and passing rivers.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	float RiverAmount = 1.f;

	UPROPERTY(EditAnywhere, Category = "Water")
	bool bKeepLandConnected = true;

	// An open sea is marked before biome assignment. Inland basins use the flood alone.
	UPROPERTY(EditAnywhere, Category = "Water")
	bool bUseSeaLevel = false;

	// Try springs this far from their outlet first. Zero keeps the unweighted seed order.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	int32 PreferredRiverSpan = 224;

	// Scale the source density independently of the depth used to fill basins.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	float SourceDensityScale = 0.05f;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	int32 SourceSpacing = 112;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	int32 StreamLength = 120;

	// Large lowland basins per million tiles. Zero leaves only ordinary ponds.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	float LargeLakeDensity = 1.f;

	// Ponds per million tiles. Zero keeps every eligible basin.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	float PondDensity = 45.f;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	int32 PondSpacing = 32;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "1"))
	float PondClusterScale = 180.f;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	float PondClusterWeight = 1.6f;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	int32 MaxLakeSize = 600;

	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0"))
	int32 MaxStraightRun = 24;

	// Blended before the resource pass applies its forest edge. Negative values let a neighbouring
	// forest fade out before the divide, even where two wooded regions meet a dry one.
	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "-2", ClampMax = "1"))
	float TreeDensity = 0.f;

	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0", ClampMax = "255"))
	int32 TreeLine = 255;

	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0", ClampMax = "255"))
	int32 BroadleafLimit = 7;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "255"))
	int32 SnowLine = 255;

	UPROPERTY(EditAnywhere, Category = "Terrain", meta = (ShowOnlyInnerProperties))
	FRegionTerrainSettings Terrain;

	// Resource meshes this region draws one of Rocks in place of. Looks only: what stands where is the same.
	UPROPERTY(EditAnywhere, Category = "Look")
	TArray<TSoftObjectPtr<UStaticMesh>> ReplacedRocks;

	UPROPERTY(EditAnywhere, Category = "Look")
	TArray<FRegionRock> Rocks;

	// Applied to the first material of resources and ground cover.
	UPROPERTY(EditAnywhere, Category = "Look")
	TArray<FRegionMaterialSwap> Materials;

	// How much of the decoration set's ground cover grows here.
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float GroundCover = 1.f;

	UPROPERTY(EditAnywhere, Category = "Farm")
	bool bPreferFarm = false;

	UPROPERTY(EditAnywhere, Category = "Biomes", meta = (ClampMin = "0", ClampMax = "1"))
	float UplandMoisture = 0.68f;

	UPROPERTY(EditAnywhere, Category = "Biomes")
	EBiomeType Lowland = EBiomeType::Plains;

	UPROPERTY(EditAnywhere, Category = "Biomes")
	EBiomeType Upland = EBiomeType::Forest;
};


// Shape of the range sampled by Terrain Noise. Distances are in tiles, heights in levels.
USTRUCT()
struct CHILLFARMGAME_API FRegionReliefSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "1"))
	float PeakSpacing = 142.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float MinPeak = 83.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float MaxPeak = 94.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float RidgeHeight = 8.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float FoldHeight = 2.8f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float CrestWarp = 0.48f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "1"))
	float TaperDistance = 220.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float NoisePerLevel = 0.04f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "1"))
	float RidgeSpacing = 256.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float MinSaddle = 25.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float MaxSaddle = 42.f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float MinGrade = 0.53f;

	UPROPERTY(EditAnywhere, Category = "Relief", meta = (ClampMin = "0"))
	float MaxGrade = 0.79f;
};


// Generation settings of one region.
UCLASS()
class CHILLFARMGAME_API URegionData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Region", meta = (ShowOnlyInnerProperties))
	FRegionSettings Settings;
};
