#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TileData.h"
#include "TileMutation.h"

#include "FarmlandRevert.generated.h"

class AWeedVisuals;
class FTileGrid;
class UCropSubsystem;
class UTileWorldSubsystem;

// What a tracked tile has become. At global scope: the header tool cannot reflect a type declared
// inside a namespace, and the save stores this enum by name.
UENUM()
enum class EFarmlandRevertStage : uint8
{
	Farmland,
	Dirt,
};


// Untended farmland going back to nature: farmland -> dirt -> grass.
//
// A neglected night ends a day on which the farmland had no crop and no water left.
// After GetNightsToDirt() neglected nights in a row the farmland becomes Dirt.
// That Dirt becomes Grass after GetNightsToGrass() more neglected nights.
// A day with water or a crop on the tile puts the count back to zero. Dirt that was never farmland
// is never tracked and never changes.
namespace FarmlandRevert
{
	// Tunable counts, backed by CVars (CFG.Farming.NeglectedNightsToDirt, ...NeglectedNightsToGrass,
	// ...NeglectedNightsToWeeds).
	CHILLFARMGAME_API int32 GetNightsToDirt();
	CHILLFARMGAME_API int32 GetNightsToGrass();

	// Neglected nights on farmland before it grows weeds. Weeds need nothing of their own: they are
	// worked out from the tracked neglect counts (UFarmlandRevertSubsystem::HasWeeds).
	CHILLFARMGAME_API int32 GetNightsToWeeds();

	// Type-only changes, like TileFarming::MakeTill: fertility, moisture and height stay as they are.
	CHILLFARMGAME_API FTileMutation MakeRevertToDirt();
	CHILLFARMGAME_API FTileMutation MakeRevertToGrass();

	// The step name for the tile history, next to TileFarming::OvernightStep.
	inline const FName RevertStep = TEXT("Revert");

	// How long a tracked tile has been neglected in its stage.
	struct FNeglectedTile
	{
		EFarmlandRevertStage Stage = EFarmlandRevertStage::Farmland;
		int32 Nights = 0;
	};
}


// The neglected-night tracking for a world: which tiles are farmland on their way back to nature,
// and how many nights each has been left alone.
//
// Sparse tracking next to the tile map, like UCropSubsystem: most farmland is cared for and never
// tracked. The day cycle runs ProcessOvernight before evaporation, so water left from earlier
// days counts too. Tile changes go through UTileWorldSubsystem::MutateTiles as a Simulation change.
UCLASS()
class CHILLFARMGAME_API UFarmlandRevertSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// Follows this tile world and the crops. Done by Initialize in a real world; tests call it on
	// their own.
	void Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops);

	// One night for every farmland tile of the grid: counts neglected nights, resets cared-for ones,
	// applies Farmland -> Dirt and Dirt -> Grass through UTileWorldSubsystem::MutateTiles (a
	// Simulation change). Called by the day cycle before evaporation. Returns the number of tiles
	// that changed.
	int32 ProcessOvernight();

	// Tracked tiles; for tests and debug.
	int32 GetTrackedCount() const { return Tracked.Num(); }

	// The tracked counts, for the save system. Read-only view.
	const TMap<FIntPoint, FarmlandRevert::FNeglectedTile>& GetTracked() const { return Tracked; }

	// Replaces the tracked counts with the given ones (loading a save). Entries whose tile is no
	// longer the stage they say are dropped by ProcessOvernight on the next night; nothing is
	// validated here.
	void SetTracked(const TMap<FIntPoint, FarmlandRevert::FNeglectedTile>& InTracked);

	// Whether the tile now has weeds, answered from the tracked neglect counts: a farmland entry
	// once it has GetNightsToWeeds() neglected nights, a dirt entry always. False for an untracked
	// tile, for an entry whose tile no longer matches the entry's stage (tilled, built on), and for
	// a tile a crop or something else stands on.
	bool HasWeeds(const FIntPoint& InTile) const;

	// Every tile with weeds now.
	TArray<FIntPoint> GetWeedyTiles() const;

	// How many of the eight tiles around this one have weeds: what a crop here competes with (WeedRules).
	int32 CountWeedsBeside(const FIntPoint& InTile) const;

	// Pulls the weeds off farmland; its neglect count starts again. Not on dirt, which is cleared by tilling it.
	// Returns false when there was nothing to pull.
	bool ClearWeeds(const FIntPoint& InTile);

	const UTileWorldSubsystem* GetTileWorld() const { return TileWorld.Get(); }

public:
	// Weeds may have grown or gone somewhere.
	FSimpleMulticastDelegate OnWeedsChanged;

private:
	void DropStaleEntries(const FTileGrid& InGrid);
	void HandleWorldReset();
	void HandleTilesChanged(TConstArrayView<FIntPoint> InTiles);
	void UnbindFromTileWorld();

private:
	TMap<FIntPoint, FarmlandRevert::FNeglectedTile> Tracked;
	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UCropSubsystem> Crops;

	UPROPERTY(Transient)
	TObjectPtr<AWeedVisuals> Visuals = nullptr;
};
