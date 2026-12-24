#pragma once

#include "CoreMinimal.h"

#include "CropRipeness.h"
#include "HarvestQuality.h"

#include "CropGrowth.generated.h"

class UCropType;


// How far one planted crop has grown.
USTRUCT(BlueprintType)
struct FCropState
{
	GENERATED_BODY()

	// Index into UCropType::Stages.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 Stage = 0;

	// Whole nights of growth spent in the current stage.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 DaysInStage = 0;

	// Growth on top of DaysInStage, in hundredths of a night.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 Progress = 0;

	// CropGrowth::MinHealth to 100. Decides the quality and size of the harvest.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 Health = 100;

	// Nights without enough water weigh more one after another (CropGrowthPoints).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 Stress = 0;

	// How much compost it was given: a FertilizerBoost grade. Used up by the harvest.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 Fertilizer = 0;

	// Nights it has waited for the harvest.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 NightsRipe = 0;

	// Pests eat at its health every night until the farmer picks them off (UCropSubsystem::PassPestNight).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	bool bPests = false;

	// Its place in a giant crop, 1 to GiantCrop::NumParts row by row; 0 for a crop of its own. Only counts while the
	// whole square is there (UCropSubsystem::FindGiant).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	uint8 GiantPart = 0;

	bool operator==(const FCropState& Other) const
	{
		return Stage == Other.Stage && DaysInStage == Other.DaysInStage && Progress == Other.Progress && Health == Other.Health
			&& Stress == Other.Stress && Fertilizer == Other.Fertilizer && NightsRipe == Other.NightsRipe && bPests == Other.bPests
			&& GiantPart == Other.GiantPart;
	}
};


// A crop standing on a tile: what it is and how far it has grown.
USTRUCT(BlueprintType)
struct FPlantedCrop
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	TObjectPtr<const UCropType> Type = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	FCropState State;
};


// What a harvest of a crop would give now.
struct FCropHarvest
{
	// Items, at least 1 for a crop that can be harvested. A rotten crop gives rotten crops instead of produce.
	int32 Count = 0;
	EHarvestQuality Quality = EHarvestQuality::Normal;
	bool bRotten = false;
};


// The growth rules. Pure: they read a crop type and change one state, nothing else.
namespace CropGrowth
{
	// The growth rate before the soil and the neighbours count. With it, land as it is generated (a fertility
	// of about 50) gives a crop one normal night of growth per night.
	inline constexpr float BaseRate = 1.4f;

	// Neglect and storms never bring a crop below this health, so neither kills it.
	inline constexpr int32 MinHealth = 10;

	// The health a storm costs a crop it hits.
	inline constexpr int32 StormDamage = 30;

	// The health pests cost a crop each night. A watered crop gets half of it back.
	inline constexpr int32 PestDamage = 20;

	// Nights a crop stays ripe, then overripe, then rotten, before it falls.
	inline constexpr FCropRipenessWindows Windows = { 7, 7, 7 };

	// A type that can be planted: at least one stage to grow in and a ripe stage.
	CHILLFARMGAME_API bool IsPlantable(const UCropType* InType);

	// In its last stage, waiting for the harvest.
	CHILLFARMGAME_API bool IsRipe(const FCropState& InState, const UCropType& InType);

	// Nights still needed to ripen at this growth a night; 0 when ripe.
	CHILLFARMGAME_API int32 DaysUntilRipe(const FCropState& InState, const UCropType& InType, float InGrowth = 1.f);

	// One night passes. InGrowth is what it is worth, in normal nights: 1 for a watered crop on ordinary soil,
	// 0 for a dry one. The crop moves on once it has grown the stage's nights. A ripe crop does not change.
	// Returns true when the stage changed (the crop looks different).
	CHILLFARMGAME_API bool GrowOvernight(FCropState& InOutState, const UCropType& InType, float InGrowth);

	// The night's water relieves or stresses the crop. Never below MinHealth.
	CHILLFARMGAME_API void ApplyWater(FCropState& InOutState, float InWaterFactor);

	// Takes health, never below MinHealth.
	CHILLFARMGAME_API void Hurt(FCropState& InOutState, int32 InHealth);

	// What waiting for the harvest has made of a ripe crop. Ripe for one that still grows.
	CHILLFARMGAME_API ECropRipeness GetRipeness(const FCropState& InState, const UCropType& InType);

	// A ripe crop waits one more night. Returns what it is now.
	CHILLFARMGAME_API ECropRipeness WaitOvernight(FCropState& InOutState, const UCropType& InType);

	// What harvesting it now gives. Count is 0 when it is not ripe.
	CHILLFARMGAME_API FCropHarvest GetHarvest(const FCropState& InState, const UCropType& InType);

	// What is left after a harvest. Returns false when the crop is gone; otherwise the state is
	// reset to the type's regrow stage and keeps only its health and stress.
	CHILLFARMGAME_API bool Regrow(FCropState& InOutState, const UCropType& InType);
}
