#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "FarmCalendar.h"
#include "SoilWater.h"
#include "CropType.generated.h"


// One look of a growing crop and how long it keeps it.
USTRUCT(BlueprintType)
struct FCropStage
{
	GENERATED_BODY()

	// Watered nights the crop spends in this stage before it moves to the next one. Ignored on the
	// last stage: that one is the ripe crop and waits for the harvest.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop", meta = (ClampMin = "1"))
	int32 Days = 1;

	// Soft: a crop type's art loads when the crop is first drawn (or ahead of that, see
	// UCropType::GetAssetPaths), not with every asset that mentions the crop type.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	TSoftObjectPtr<UStaticMesh> Mesh;

	// Optional. The mesh's own material when empty.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	TSoftObjectPtr<UMaterialInterface> Material;

	// Scale of the mesh. The mesh stands on the tile's surface, centred on the tile, whatever its pivot.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	FVector Scale = FVector::OneVector;
};


// A kind of crop: its growth stages and what a harvest gives.
//
// Read-only data. The planted crops themselves live in UCropSubsystem, keyed by tile; they only point
// at their type. The class default object is a working placeholder crop made of engine shapes, so the
// farming loop can be played before any crop asset exists.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UCropType : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UCropType();

	int32 NumStages() const { return Stages.Num(); }
	int32 GetLastStage() const { return Stages.Num() - 1; }

	// Watered nights from planting to ripe.
	int32 GetDaysToRipe() const;

	// Whether the crop grows in this season. An empty Seasons list means all year.
	bool GrowsIn(EFarmSeason InSeason) const;

	// Every stage's mesh and material, for loading them ahead of use.
	void GetAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	FText DisplayName;

	// From the seed to the ripe crop. The last stage is the one that can be harvested.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	TArray<FCropStage> Stages;

	// How much the wind moves it, 0..1. Needs a material with the wind sway (M_ToonProp), which reads
	// it as per-instance custom data 0.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop", meta = (ClampMin = "0", ClampMax = "1"))
	float WindResponse = 0.6f;

	// How many items one harvest gives.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop", meta = (ClampMin = "1"))
	int32 HarvestYield = 1;

	// Money one harvested item brings when shipped, before the market has had much of it (MarketPrice).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop|Economy", meta = (ClampMin = "0"))
	int32 SellPrice = 25;

	// Money one seed costs at the seed stall.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop|Economy", meta = (ClampMin = "0"))
	int32 SeedPrice = 10;

	// The stage a harvested crop goes back to and grows again from (bushes, vines). None: the crop is
	// gone after the harvest.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop", meta = (ClampMin = "-1"))
	int32 RegrowStage = INDEX_NONE;

	// The seasons the crop grows in. Empty means all year. Out of season a watered crop only waits, and a
	// crop that does not grow in winter dies in the first frost.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	TArray<EFarmSeason> Seasons;

	// The water level the crop wants in the soil.
	UPROPERTY(EditAnywhere, Category = "Crop")
	FSoilWaterRange WaterRange;
};
