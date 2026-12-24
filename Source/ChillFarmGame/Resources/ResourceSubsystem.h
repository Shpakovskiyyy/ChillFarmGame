#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ResourceType.h"

#include "ResourceSubsystem.generated.h"

class UTileWorldSubsystem;
struct FTileChange;
struct FTileChangeContext;


// Tiles whose resource appeared or went away.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnResourcesChanged, TConstArrayView<FIntPoint>);


// The resources of a world (trees, rocks, bushes, forage), keyed by tile coordinate, like crops.
//
// The generator hands over what the Resources pass placed; gameplay removes and adds single ones.
// The subsystem keeps the tile's Occupied flag in step: removing a resource clears it, adding one sets
// it, both through UTileWorldSubsystem so every listener hears about it. It also follows the tile
// world: a resource whose tile stops being ground it can stand on, or loses Occupied (an editor tool,
// a loaded save), goes away, and a dropped map removes them all.
//
// What was generated is kept next to what is there now, so a save can store only the differences.
UCLASS()
class CHILLFARMGAME_API UResourceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Follows this tile world. Done by Initialize in a real world; tests call it on their own.
	void BindToTileWorld(UTileWorldSubsystem& InTileWorld);

public:
	const FTileResource* FindResource(const FIntPoint& InTile) const { return Resources.Find(InTile); }
	bool HasResource(const FIntPoint& InTile) const { return Resources.Contains(InTile); }
	int32 NumResources() const { return Resources.Num(); }
	const TMap<FIntPoint, FTileResource>& GetResources() const { return Resources; }
	const UTileWorldSubsystem* GetTileWorld() const { return TileWorld.Get(); }

	// Whether the generated map had a resource here (it may have been removed since).
	bool WasGenerated(const FIntPoint& InTile) const { return Generated.Contains(InTile); }
	const FTileResource* FindGenerated(const FIntPoint& InTile) const { return Generated.Find(InTile); }

	// Takes over what generation placed, replacing everything. Their tiles are already Occupied in the
	// grid the generator handed over, so no tile changes. Call after UTileWorldSubsystem::SetGrid.
	void SetGeneratedResources(TConstArrayView<FTileResource> InResources);

	// Removes the resource on the tile and clears its Occupied flag. False when there is none.
	bool RemoveResource(const FIntPoint& InTile, const FTileChangeContext& InContext);

	// Tiles where nothing may stand (village doors and the well), set by UVillageSubsystem after
	// BuildPlan. Replaces the old set; a cleared or rebuilt map starts with an empty one.
	void SetKeepClear(TSet<FIntPoint> InTiles);

	const TSet<FIntPoint>& GetKeepClear() const { return KeepClear; }

	// Tiles where no felled tree grows back (around villages and the farm's buildings). Bushes and rocks may stand there.
	// A cleared or rebuilt map starts with none.
	void AddTreeless(const TSet<FIntPoint>& InTiles) { Treeless.Append(InTiles); }
	bool IsTreeless(const FIntPoint& InTile) const { return Treeless.Contains(InTile); }

	// Ground it can stand on (see ResourceRules), not occupied, a type set, not kept clear.
	bool CanAddResource(const FTileResource& InResource) const;

	// Puts a resource on its tile and marks the tile Occupied (regrowth, a loaded save).
	bool AddResource(const FTileResource& InResource, const FTileChangeContext& InContext);

	// Puts back what generation had placed on this tile, after a load has made the tile Occupied again.
	// False when there was nothing, something stands there now, or a village keeps the tile clear.
	bool RestoreGenerated(const FIntPoint& InTile);

	// Puts back what generation had placed here, at this size (FTileResource::Growth), and marks the tile Occupied.
	bool Regrow(const FIntPoint& InTile, float InGrowth, const FTileChangeContext& InContext);

	// Changes the size of what stands here. False when nothing does.
	bool SetGrowth(const FIntPoint& InTile, float InGrowth);

	// Removes every resource without touching tiles (the map is going away or being replaced).
	void RemoveAll();

public:
	FOnResourcesChanged OnResourcesChanged;

	// Everything was replaced or removed at once: redraw it all.
	FSimpleMulticastDelegate OnResourcesReset;

private:
	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldReset();
	void UnbindFromTileWorld();

private:
	UPROPERTY()
	TMap<FIntPoint, FTileResource> Resources;

	UPROPERTY()
	TMap<FIntPoint, FTileResource> Generated;

	UPROPERTY()
	TSet<FIntPoint> KeepClear;

	UPROPERTY()
	TSet<FIntPoint> Treeless;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;

	// Set while this subsystem changes a tile itself, so its own change does not remove the resource again.
	bool bChangingTiles = false;
};
