#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "EBiomeType.h"
#include "RegionData.generated.h"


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


// A value copy travels with the passes, so the worker never reads an editable region asset.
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

	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0", ClampMax = "1"))
	float TreeDensity = 0.f;

	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0", ClampMax = "255"))
	int32 TreeLine = 29;

	UPROPERTY(EditAnywhere, Category = "Trees", meta = (ClampMin = "0", ClampMax = "255"))
	int32 BroadleafLimit = 7;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "255"))
	int32 SnowLine = 48;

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
