#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "FarmCalendar.h"
#include "SoilFertility.h"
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

	// The stage's own art, drawn at its real size with its own material. While it is not there (nobody ran the
	// import, AssetTools/tools/ue_import_crops.py), Mesh stands in for it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	TSoftObjectPtr<UStaticMesh> Model;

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

	// Tints an engine shape that stands in for art. Not used with a Material, or while fully transparent.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	FColor Color = FColor(0, 0, 0, 0);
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

	// Names the crop for rotation and companions.
	FName GetCropId() const { return GetFName(); }

	// Watered nights from planting to ripe, on soil and in a place where it grows at normal speed.
	int32 GetDaysToRipe() const;

	// Whether the crop grows in this season. An empty Seasons list means all year.
	bool GrowsIn(EFarmSeason InSeason) const;

	// Whether a model's asset exists, without loading it.
	static bool HasModel(const TSoftObjectPtr<UStaticMesh>& InModel);

	// How much the wind moves a stage, 0..1: a seed in the ground not at all, the others by their WindResponse.
	float GetWindResponse(int32 InStage) const { return InStage > 0 ? WindResponse : 0.f; }

	// What every stage and the giant crop are drawn with, for loading it ahead of use.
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

	// What it does to the soil with every night it grows.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	ECropDemand Demand = ECropDemand::Light;

	// Shades the crops around it once it is past its first stage.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	bool bTall = false;

	// Ground into flour (Mill). Never made into preserves, which would beat the bread.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	bool bGrain = false;

	// Nine ripe ones in a square can grow together into a giant one (GiantCrop).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	bool bCanBeGiant = false;

	// The giant crop's own art, drawn at its real size. The ripe crop, made bigger, stands in for it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crop")
	TSoftObjectPtr<UStaticMesh> GiantModel;

	// The water level the crop wants in the soil.
	UPROPERTY(EditAnywhere, Category = "Crop")
	FSoilWaterRange WaterRange;
};
