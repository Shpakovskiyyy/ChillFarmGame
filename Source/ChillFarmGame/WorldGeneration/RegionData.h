#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "EBiomeType.h"
#include "RegionData.generated.h"


// A value copy travels with the passes, so the worker never reads an editable region asset.
USTRUCT()
struct CHILLFARMGAME_API FRegionSettings
{
	GENERATED_BODY()

	// Ground level before relief, and the strength of the hills and ridges above it.
	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "10"))
	float BaseHeight = 1.48f;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "0", ClampMax = "3"))
	float Roughness = 0.68f;

	UPROPERTY(EditAnywhere, Category = "Elevation", meta = (ClampMin = "1", ClampMax = "253"))
	int32 MaxLevel = 3;

	// Surface level at the region's end of a river, in elevation levels.
	UPROPERTY(EditAnywhere, Category = "Water", meta = (ClampMin = "0", ClampMax = "9"))
	int32 WaterLevel = 0;

	UPROPERTY(EditAnywhere, Category = "Biomes")
	EBiomeType Lowland = EBiomeType::Plains;

	UPROPERTY(EditAnywhere, Category = "Biomes")
	EBiomeType Upland = EBiomeType::Forest;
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
