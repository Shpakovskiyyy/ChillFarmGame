#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "CropGrowth.h"

#include "CropSubsystem.generated.h"

class ACropVisuals;
class UCropType;
class UTileWorldSubsystem;
struct FTileChange;


// Tiles whose crop appeared, changed stage or went away.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCropsChanged, TConstArrayView<FIntPoint>);

// A crop was harvested: where, what, and how many items it gave.
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnCropHarvested, const FIntPoint&, const UCropType&, int32);


// The crops of a world, keyed by tile coordinate.
//
// Crops are sparse objects next to the tile map, not part of FTileData: most tiles never hold one,
// and a crop knows things a tile does not (its type, its age). The subsystem listens to the tile
// world: a crop whose tile stops being farmland is removed, and a new or dropped map removes them all.
// It reads soil water before the day cycle evaporates it and never changes tiles itself.
UCLASS()
class CHILLFARMGAME_API UCropSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// Follows this tile world. Done by Initialize in a real world; tests call it on their own.
	void BindToTileWorld(UTileWorldSubsystem& InTileWorld);

public:
	const FPlantedCrop* FindCrop(const FIntPoint& InTile) const { return Crops.Find(InTile); }
	bool HasCrop(const FIntPoint& InTile) const { return Crops.Contains(InTile); }
	int32 NumCrops() const { return Crops.Num(); }
	const TMap<FIntPoint, FPlantedCrop>& GetCrops() const { return Crops; }
	const UTileWorldSubsystem* GetTileWorld() const { return TileWorld.Get(); }

	// Empty farmland and a crop type with a ripe stage.
	bool CanPlant(const FIntPoint& InTile, const UCropType* InType) const;
	bool Plant(const FIntPoint& InTile, const UCropType& InType);

	bool CanHarvest(const FIntPoint& InTile) const;

	// Takes the ripe crop. It either goes back to its regrow stage or is removed.
	// Returns the number of items it gave, 0 when there was nothing to harvest.
	int32 Harvest(const FIntPoint& InTile);

	// One night for every crop. Only water levels inside the crop's range count towards growth.
	// InDay is the day the night ends: a crop only grows in the seasons its type lists, and a crop
	// out of season keeps its state, waiting. The crops on InSkipped lose the night. Returns how many crops
	// changed stage.
	int32 GrowOvernight(int32 InDay, const TSet<FIntPoint>& InSkipped = TSet<FIntPoint>());

	// The crops this night would bring on: watered, in season and not ripe yet.
	TArray<FIntPoint> GetGrowingTonight(int32 InDay) const;

	// The crops a night this cold (degrees Celsius) kills: at frost, all that do not grow in winter.
	TArray<FIntPoint> GetKilledBy(int32 InNightTemperature) const;

	// Removes the crops the night's cold kills, ripe ones too. The farmland stays. Returns how many died.
	int32 Freeze(int32 InNightTemperature);

	// Puts back a crop from a save game: planted like Plant (empty farmland only), then set to the
	// saved growth state, clamped to the type's stages in case the asset changed since.
	bool RestoreCrop(const FIntPoint& InTile, const UCropType& InType, const FCropState& InState);

	// Removes every crop. Loading a save starts from an empty field.
	void RemoveAll();

public:
	FOnCropsChanged OnCropsChanged;
	FOnCropHarvested OnCropHarvested;

private:
	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldReset();
	void UnbindFromTileWorld();

private:
	UPROPERTY()
	TMap<FIntPoint, FPlantedCrop> Crops;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;

	UPROPERTY(Transient)
	TObjectPtr<ACropVisuals> Visuals = nullptr;
};
