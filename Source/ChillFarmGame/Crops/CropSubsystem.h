#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "CropGrowth.h"
#include "CropRotation.h"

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

	// What harvesting the tile now gives; a Count of 0 when there is nothing to harvest.
	FCropHarvest GetHarvest(const FIntPoint& InTile) const;

	// The middle of the giant crop the tile is part of; not set for a crop of its own.
	TOptional<FIntPoint> FindGiant(const FIntPoint& InTile) const;

	// Every tenth morning, squares of nine ripe crops of one kind on level ground grow together into giant ones
	// (GiantCrop). Returns how many formed.
	int32 FormGiants(int32 InDay);

	// Takes the ripe crop, a rotten one too, and all nine parts of a giant one at once. It either goes back to its regrow stage or is removed.
	// Returns the number of items it gave, 0 when there was nothing to harvest.
	int32 Harvest(const FIntPoint& InTile);

	// Removes a crop that still grows and gives nothing; a ripe or rotten one is harvested instead. The farmland stays.
	// Returns false when there was nothing to dig up.
	bool DigUp(const FIntPoint& InTile);

	// How much the crop on the tile grows in a night with enough water, 1 being a normal night: the soil's
	// fertility, the light tall neighbours leave it, companions beside it, the crop before it and compost.
	// 1 without a crop.
	float GetGrowthSpeed(const FIntPoint& InTile) const;

	// Whether compost would still speed up the crop on the tile, and giving it some.
	bool CanFertilize(const FIntPoint& InTile) const;
	bool Fertilize(const FIntPoint& InTile);

	// One night for every crop. How well the water level suits the crop scales its growth and moves its health.
	// A ripe crop waits, turns overripe and rotten, and falls in the end.
	// InDay is the day the night ends: a crop only grows in the seasons its type lists, and a crop
	// out of season keeps its state, waiting. The crops on InSkipped lose the night. Returns how many crops
	// changed stage. OutFallen gets the crops that fell and are gone, for SowFallen; one that grows back is not listed.
	int32 GrowOvernight(int32 InDay, const TSet<FIntPoint>& InSkipped = TSet<FIntPoint>(),
		TMap<FIntPoint, const UCropType*>* OutFallen = nullptr);

	// Crops that fell seed themselves (SelfSeeding) on empty farmland with nothing on it, not among the weeds on
	// InWeedy. Returns how many seedlings came up.
	int32 SowFallen(int32 InSeed, int32 InDay, const TMap<FIntPoint, const UCropType*>& InFallen, const TSet<FIntPoint>& InWeedy);

	// The crops this night would bring on: with any useful water, in season and not ripe yet.
	TArray<FIntPoint> GetGrowingTonight(int32 InDay) const;

	// A storm hits some of the crops that no shelter protects and costs them health. The same seed and day hit
	// the same tiles. Returns how many were hit.
	int32 HitByStorm(int32 InSeed, int32 InDay, TConstArrayView<FIntPoint> InShelters);

	// Pests in the night that ends InDay. They cost the crops that had them health, then spread and come to new ones:
	// only in summer, only to crops still growing, and never near a scarecrow. Out of summer they are gone.
	// Returns how many crops have them in the morning.
	int32 PassPestNight(int32 InSeed, int32 InDay, TConstArrayView<FIntPoint> InScarecrows);

	bool HasPests(const FIntPoint& InTile) const;
	// Picks the pests off by hand. False when there are none.
	bool ClearPests(const FIntPoint& InTile);
	int32 CountPests() const;

	// How many crops wait for the harvest in this state.
	int32 CountRipe(ECropRipeness InRipeness) const;

	// The crops a night this cold (degrees Celsius) kills: at frost, all that do not grow in winter.
	TArray<FIntPoint> GetKilledBy(int32 InNightTemperature) const;

	// Removes the crops the night's cold kills, ripe ones too. The farmland stays. Returns how many died.
	int32 Freeze(int32 InNightTemperature);

	// Puts back a crop from a save game: planted like Plant (empty farmland only), then set to the
	// saved growth state, clamped to the type's stages in case the asset changed since.
	bool RestoreCrop(const FIntPoint& InTile, const UCropType& InType, const FCropState& InState);

	// Removes every crop and forgets what grew where. Loading a save starts from an empty field.
	void RemoveAll();

	// What each field was planted with last, for the save.
	const TMap<FIntPoint, CropRotation::FRotationMemory>& GetRotation() const { return Rotation; }
	// Ignored for a tile that is not farmland.
	void RestoreRotation(const FIntPoint& InTile, const CropRotation::FRotationMemory& InMemory);

public:
	FOnCropsChanged OnCropsChanged;
	FOnCropHarvested OnCropHarvested;

private:
	// The nine crops around InMiddle, or nothing when one is missing, of another kind or not ripe.
	TArray<FCropState*, TInlineAllocator<9>> FindRipeSquare(const FIntPoint& InMiddle);
	// What is left of a giant crop that lost a part are crops of their own.
	void BreakGiant(const FIntPoint& InMiddle);

	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldReset();
	void UnbindFromTileWorld();

private:
	UPROPERTY()
	TMap<FIntPoint, FPlantedCrop> Crops;

	TMap<FIntPoint, CropRotation::FRotationMemory> Rotation;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;

	UPROPERTY(Transient)
	TObjectPtr<ACropVisuals> Visuals = nullptr;
};
