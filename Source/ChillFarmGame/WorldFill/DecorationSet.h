#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EBiomeType.h"
#include "ETileType.h"
#include "DecorationSet.generated.h"

class UStaticMesh;


// One kind of ground cover: grass tufts, flowers, reeds, pebbles, mushrooms.
//
// Decoration is looks only: it never blocks, never occupies a tile and is never saved. It is
// scattered from the tile data around the player, so the same map always gets the same decoration,
// and a tile that changes (tilled, a tree chopped) gets its decoration worked out again.
USTRUCT(BlueprintType)
struct CHILLFARMGAME_API FDecorationLayer
{
	GENERATED_BODY()

	// Salts the scatter, so two layers on the same tiles do not land on the same spots. Renaming it
	// moves where the layer grows.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layer")
	FName Id;

	// Picked at random per instance.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TArray<TSoftObjectPtr<UStaticMesh>> Meshes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0.01"))
	FVector2D ScaleRange = FVector2D(0.8, 1.2);

	// How much the wind moves it, 0 (pebbles, mushrooms) to 1 (tall grass). Needs a material with the
	// wind sway (M_ToonProp), which reads it as per-instance custom data 0.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float WindResponse = 0.8f;

	// Instances per eligible tile, per biome, on average (2.5 gives two or three). 0 for biomes left out.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "16"))
	TMap<EBiomeType, float> Density;

	// Surfaces it grows on. Water is never allowed, whatever is listed; farmland and roads only when listed.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	TArray<ETileType> AllowedTiles = { ETileType::Grass };

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MinFertility = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MaxFertility = 100;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MinMoisture = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MaxMoisture = 100;

	// Distance to the nearest water in tiles, counting diagonal neighbours as 1 (1 = on the bank). Only
	// known up to WorldFillRules::MaxNeighbourDistance; further counts as "far". 0 means no limit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0"))
	int32 MaxWaterDistance = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1"))
	int32 MinWaterDistance = 1;

	// Distance to the nearest road, the same way. 0 means no limit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0"))
	int32 MaxRoadDistance = 0;

	// Whether it grows on slopes (it stays upright; the ground under it is followed).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	bool bAllowSlopes = false;

	// Whether it grows on tiles with a resource or station on them (ferns under a tree).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	bool bAllowOccupied = false;

	// Groups instances into patches: 0 spreads them evenly, 1 leaves gaps where the patch noise is low.
	// ClumpScale is the noise frequency per tile (smaller gives bigger patches).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement|Clumps", meta = (ClampMin = "0", ClampMax = "1"))
	float Clumping = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement|Clumps", meta = (ClampMin = "0.001"))
	float ClumpScale = 0.1f;

	// Average instances on a tile of this biome. 0 for biomes left out.
	float GetDensity(EBiomeType InBiome) const;
};


// The decoration layers the world is dressed with, set in Project Settings > Game > World Fill.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UDecorationSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decoration", meta = (TitleProperty = "Id"))
	TArray<FDecorationLayer> Layers;
};
