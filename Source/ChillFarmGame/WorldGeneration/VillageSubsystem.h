#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "VillagePlan.h"

#include "VillageSubsystem.generated.h"

class UResourceSubsystem;
class UTileWorldSubsystem;
struct FTownPlan;


// Which villages stand on the live map and which building is on which tile.
//
// The plan is derived from the map as generated and the seed (like the village centres and the
// weather), so nothing about it is saved: it is built again from the same inputs. BuildPlan removes
// the resources that stand under a footprint (through UResourceSubsystem, which clears their Occupied
// flag) and then marks every footprint tile Occupied. It never reads the live grid to lay the villages
// out: the caller passes the map as generated, before a save is applied, so tilled tiles cannot move
// a building.
UCLASS()
class CHILLFARMGAME_API UVillageSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Follows this tile world: a cleared or rebuilt map forgets the plan. The resource subsystem is
	// found through the tile world's own collection in a real world; tests with NewObject'd objects
	// have no UWorld, so BindToTileWorld looks the resource subsystem up by its GetTileWorld().
	void BindToTileWorld(UTileWorldSubsystem& InTileWorld);

	// Builds the plan for InCentres from the map as generated (InGrid, before a save is applied):
	// removes the resources under any footprint, on door rows and around wells, then marks every footprint
	// tile Occupied. No building takes a tile of InReserved. Call it after the generated resources are set.
	// InTown, laid out while the map was generated, becomes the first village. Its fences are marked Occupied too.
	void BuildPlan(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres, int32 InSeed,
		TConstArrayView<FIntPoint> InReserved = {}, const FTownPlan* InTown = nullptr);

	// In the order the generator picked them, best first.
	const TArray<FVillagePlan>& GetVillages() const { return Villages; }

	// The building that stands on the tile, or nullptr when none does (also after the world was
	// cleared).
	const FVillageBuilding* FindBuilding(const FIntPoint& InTile) const;

	// Under a building, or a fence, garden or the tree of the town: nothing of the player's can be there.
	bool IsBuiltOn(const FIntPoint& InTile) const { return BuildingOf.Contains(InTile) || YardTiles.Contains(InTile); }

private:
	void HandleWorldReset();
	void UnbindFromTileWorld();
	UResourceSubsystem* FindResourceSubsystem(const UTileWorldSubsystem& InTileWorld) const;

	// Rebuilds BuildingOf and YardTiles from Villages.
	void IndexPlan();

private:
	TArray<FVillagePlan> Villages;

	// Tile -> (village index, building index) into Villages, so FindBuilding needs no scan.
	TMap<FIntPoint, TPair<int32, int32>> BuildingOf;
	// The town's fences, gardens and tree.
	TSet<FIntPoint> YardTiles;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UResourceSubsystem> Resources;
};
