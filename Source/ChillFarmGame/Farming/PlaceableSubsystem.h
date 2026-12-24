#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "PlaceableRules.h"
#include "PlaceableType.h"

#include "PlaceableSubsystem.generated.h"

class APlaceableVisuals;
class UCropSubsystem;
class UResourceSubsystem;
class UTileWorldSubsystem;
struct FFarmInventory;
struct FSavedPlaceable;
struct FTileChange;
struct FTileChangeContext;


// Tiles whose placed thing appeared, went away or looks different.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlaceablesChanged, TConstArrayView<FIntPoint>);


// The things the player placed (fences, sprinklers, beehives), keyed by tile coordinate, like resources.
//
// Placing sets the tile's Occupied flag and turns farmland to dirt, because planting only asks for farmland;
// picking up clears the flag. A thing whose tile stops being ground it can stand on, or loses Occupied, goes
// away, and a dropped map removes them all. What the player can do with a thing is PlacedThings'.
//
// The night calls it directly (UDayCycleSubsystem::StartNextDay), so its work is done before the autosave.
UCLASS()
class CHILLFARMGAME_API UPlaceableSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	// Burns the campfires by the clock: with the clock stopped they do not burn down.
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// Uses these systems. Done by Initialize in a real world; tests call it on their own.
	void Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem* InCrops, UResourceSubsystem* InResources);

public:
	const FPlacedThing* FindThing(const FIntPoint& InTile) const { return Things.Find(InTile); }
	bool HasThing(const FIntPoint& InTile) const { return Things.Contains(InTile); }
	const TMap<FIntPoint, FPlacedThing>& GetThings() const { return Things; }
	TArray<FIntPoint> GetTilesOf(EPlaceableKind InKind) const;
	const UTileWorldSubsystem* GetTileWorld() const { return TileWorld.Get(); }

	// Which sides of the tile have a fence or gate, to join one that stands there or would (FenceShape::GetMask).
	uint8 GetFenceMask(const FIntPoint& InTile) const;

	// InFarmerTile is where the farmer stands, which stays free. So do village buildings, doors and wells.
	bool CanPlace(const FIntPoint& InTile, const FIntPoint& InFarmerTile = FIntPoint::NoneValue) const;

	// The same for this thing: a sap tap needs a grown tree beside it, a crab pot water.
	bool CanPlace(const FIntPoint& InTile, const UPlaceableType& InType, const FIntPoint& InFarmerTile = FIntPoint::NoneValue) const;
	bool HasWhatItNeeds(const FIntPoint& InTile, const UPlaceableType& InType) const;

	bool Place(const FIntPoint& InTile, const UPlaceableType& InType, const FTileChangeContext& InContext,
		const FIntPoint& InFarmerTile = FIntPoint::NoneValue);

	// Takes the thing off its tile. What was in it is the caller's to give back. Unset when there is none.
	TOptional<FPlacedThing> Remove(const FIntPoint& InTile, const FTileChangeContext& InContext);

	// Changes what is in a thing. False when there is none.
	bool Change(const FIntPoint& InTile, TFunctionRef<void(FPlacedThing&)> InChange);

public:
	// The night of InDay, the day that is ending: barrels fill, bees and jars work, fires go out.
	void PassNight(int32 InDay, EWeatherType InWeather);

	// The sprinklers fill the farmland they reach up to what its crop wants, less the rain that is still to come.
	// They never add to a field that has enough: too much water stops growth. Returns how many tiles got water.
	int32 WaterFields(int32 InComingRain = 0);

	// Every fire burns this many clock minutes.
	void Burn(int32 InMinutes);
	// Every workshop works this many clock minutes.
	void Work(int32 InMinutes, EWeatherType InWeather);

public:
	// Save game. The caller sorts the entries.
	void CaptureTo(TArray<FSavedPlaceable>& OutSaved) const;

	// Takes every thing off its tile, for a load.
	void RemoveAll(const FTileChangeContext& InContext);

	// Puts saved things back, after the tiles and resources. They win over a resource that stands there: it was
	// cleared before something was placed. On a changed map a thing whose ground does not allow it any more goes
	// into OutReturned with what was in it, as does one under a building on any map. Returns how many did.
	int32 Restore(TConstArrayView<FSavedPlaceable> InSaved, bool bInSameMap, TFunctionRef<bool(const FIntPoint&)> InIsUnderBuilding,
		const FTileChangeContext& InContext, FFarmInventory& OutReturned);

	// The item its Amount counts, for things that hold goods: honey, compost, sap, crabs, fruit. Otherwise nullptr.
	static const UItemType* GetGoods(const UPlaceableType& InType);

	// The thing as items, and what is in it as far as that can be carried: honey, compost, fruit, bait and what is in a jar, but not
	// water or fuel.
	static void AddAsItems(const FPlacedThing& InThing, FFarmInventory& OutItems);

public:
	FOnPlaceablesChanged OnPlaceablesChanged;

	// Everything was removed at once: redraw it all.
	FSimpleMulticastDelegate OnPlaceablesReset;

private:
	void HandleTileChanged(const FTileChange& InChange);
	void HandleWorldReset();
	void UnbindFromTileWorld();

	// CanPlace for a saved thing on a changed map: a tree or rock on the tile does not count, as Restore clears it.
	bool CanPutBack(const FIntPoint& InTile, const UPlaceableType& InType) const;
	void SetThing(const FIntPoint& InTile, const FPlacedThing& InThing, const FTileChangeContext& InContext);
	void SetOccupied(const FIntPoint& InTile, bool bInOccupied, const FTileChangeContext& InContext);
	void Notify(const FIntPoint& InTile) const;
	int32 CountTrees(const FIntPoint& InTile) const;
	int32 CountFlowers(const FIntPoint& InHive, EFarmSeason InSeason) const;

private:
	UPROPERTY()
	TMap<FIntPoint, FPlacedThing> Things;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UCropSubsystem> Crops;
	TWeakObjectPtr<UResourceSubsystem> Resources;

	UPROPERTY(Transient)
	TObjectPtr<APlaceableVisuals> Visuals = nullptr;

	// The clock minute of the day the fires have burnt and the workshops worked to. Unset after a load, which moves
	// the clock.
	TOptional<int32> BurntToMinute;

	// Set while this subsystem changes a tile itself, so its own change does not remove the thing again.
	bool bChangingTiles = false;
};
