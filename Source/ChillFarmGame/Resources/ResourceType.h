#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EBiomeType.h"
#include "ETileType.h"
#include "ResourceType.generated.h"

class UStaticMesh;


// Engine shape drawn for a resource type that has no mesh yet.
UENUM(BlueprintType)
enum class EResourcePlaceholderShape : uint8
{
	Cone,
	Sphere,
	Cube,
	Cylinder,
};


// A kind of resource the world is filled with: a tree, a rock, a bush, a forage spot.
//
// Read-only data, like UCropType. The Resources generation pass places resources from it and the
// placed ones only point at their type. Where it may go is decided per tile from the generated tile
// data (biome, surface, fertility, moisture, distance to water and roads), so the same seed always
// gives the same resources.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UResourceTypeData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Id when set, otherwise the asset's name. Stable across sessions: it salts the placement noise,
	// so renaming a type moves where it grows.
	FName GetResourceId() const;

	// Chance (0..1) that an eligible tile of this biome gets one, before spacing. 0 for biomes missing here.
	float GetDensity(EBiomeType InBiome) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

public:
	// Names the type in saves and logs. Leave empty to use the asset's name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	FText DisplayName;

	// Whether it blocks walking. A blocking resource never cuts a farm site off from the roads: the
	// pass drops the ones that would.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resource")
	bool bBlocksMovement = true;

	// Looks to pick from, one per placed resource. Drawn from the resource map later; placement does
	// not need them.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TArray<TSoftObjectPtr<UStaticMesh>> Meshes;

	// Random uniform scale range of a placed resource.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0.01"))
	FVector2D ScaleRange = FVector2D(0.9, 1.1);

	// How much the wind moves it: 0 for rocks and stumps, about 0.25 for trees, 0.5 for bushes. Needs
	// a material with the wind sway (M_ToonProp), which reads it as per-instance custom data 0.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float WindResponse = 0.f;

	// Drawn while Meshes is empty: an engine shape (1 m across) scaled by PlaceholderSize, in PlaceholderColor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	EResourcePlaceholderShape PlaceholderShape = EResourcePlaceholderShape::Cone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0.01"))
	FVector PlaceholderSize = FVector(0.8, 0.8, 2.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	FLinearColor PlaceholderColor = FLinearColor(0.2f, 0.5f, 0.15f);

	// Chance (0..1) per eligible tile, per biome. Forest trees high, plains low, none in biomes left out.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "1"))
	TMap<EBiomeType, float> Density;

	// Surfaces it may stand on. Water, roads and farmland are never allowed, whatever is listed.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	TArray<ETileType> AllowedTiles = { ETileType::Grass, ETileType::Dirt };

	// Smallest distance between two resources of this type, in tiles (centre to centre). 1 lets them
	// stand on neighbouring tiles.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1", ClampMax = "16"))
	int32 MinSpacing = 2;

	// Fertility and moisture (0..100) of the tiles it grows on.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MinFertility = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MaxFertility = 100;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MinMoisture = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0", ClampMax = "100"))
	int32 MaxMoisture = 100;

	// Distance to the nearest water in tiles (1 = next to it). MaxWaterDistance 0 means no limit.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1"))
	int32 MinWaterDistance = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0"))
	int32 MaxWaterDistance = 0;

	// Distance to the nearest road in tiles. 1 allows the tiles beside a road; 2 keeps them clear.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "1"))
	int32 MinRoadDistance = 2;

	// Keeps it off the top edge of a cliff, where it would hang over the drop.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	bool bAvoidCliffEdges = true;

	// Groups placements into clumps and gaps: 0 spreads them evenly, 1 puts them only where the clump
	// noise is high. ClumpScale is the noise frequency per tile (smaller gives bigger clumps).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement|Clumps", meta = (ClampMin = "0", ClampMax = "1"))
	float Clumping = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement|Clumps", meta = (ClampMin = "0.001"))
	float ClumpScale = 0.08f;
};


// The resource types a map is filled with. Placed in list order, so put the big ones (trees) first:
// later types only take the tiles that are still free.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UResourceSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	// Empty slots and two types with the same id.
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resources")
	TArray<TObjectPtr<UResourceTypeData>> Types;
};


// One placed resource. Plain data with a pointer to its type, written by the Resources pass and kept
// by tile at runtime.
USTRUCT(BlueprintType)
struct CHILLFARMGAME_API FTileResource
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource")
	FIntPoint Tile = FIntPoint::ZeroValue;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource")
	TObjectPtr<UResourceTypeData> Type = nullptr;

	// Which of the type's meshes it uses.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource")
	uint8 Variant = 0;

	// For everything else random about its look (scale, yaw), so it looks the same every time.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource")
	int32 Seed = 0;

	// Its size against a grown one: below 1 while a felled tree grows back (UWildSubsystem).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource")
	float Growth = 1.f;
};
