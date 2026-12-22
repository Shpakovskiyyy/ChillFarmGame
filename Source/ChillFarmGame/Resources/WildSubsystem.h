#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WildRules.h"

#include "WildSubsystem.generated.h"

class AWildVisuals;
class UItemType;
class UResourceSubsystem;
class UTileWorldSubsystem;
struct FTileChange;


// A tile and the day something happened there: a tree felled, a bush picked.
USTRUCT()
struct FSavedWildDay
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	int32 Day = 0;
};


USTRUCT()
struct FSavedForage
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	UPROPERTY()
	EForageKind Kind = EForageKind::Herbs;
};


// Everything a save keeps of the wild. Empty in older saves: nothing grows back that was felled before.
USTRUCT()
struct FSavedWild
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FSavedWildDay> Felled;

	UPROPERTY()
	TArray<FSavedWildDay> Picked;

	// What still lies around today.
	UPROPERTY()
	TArray<FSavedForage> Forage;
};


// Something to pick with bare hands.
struct FWildPick
{
	const UItemType* Item = nullptr;
	int32 Count = 0;

	bool IsValid() const { return Item && Count > 0; }
};


// What changed: these tiles, or everything when empty.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnWildChanged, TConstArrayView<FIntPoint>);


// The land that recovers by itself: trees the farmer felled grow back, berry bushes fill again, and herbs and
// mushrooms lie around for a day.
//
// UResourceSubsystem still says what stands where. This one only remembers days: what was felled or picked, and
// when. Trees that were cleared by anything but the farmer (a village, the henhouse) are not remembered, so they
// stay gone. Forage is not a resource: it blocks nothing and its tile is not Occupied.
UCLASS()
class CHILLFARMGAME_API UWildSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// Done by Initialize in a real world; tests call it on their own.
	void Bind(UTileWorldSubsystem& InTileWorld, UResourceSubsystem& InResources);

public:
	// The farmer felled the tree that stood here at this size. A sapling is dug out for good.
	void NoteFelled(const FIntPoint& InTile, float InGrowth);

	// What can be picked on the tile now. Not valid when there is nothing. A better hoe digs out more clay.
	FWildPick FindPick(const FIntPoint& InTile, int32 InHoeLevel = 0) const;

	// Takes it. The caller gives it to the farmer.
	FWildPick Pick(const FIntPoint& InTile, int32 InHoeLevel = 0);

	// Berries on the tile's bush; 0 for a bush that bears none.
	int32 GetBerries(const FIntPoint& InTile) const;

	// A new morning: trees grow, forage is new. InFarmerTile is where the farmer stands: nothing grows into them, and
	// forage lies around there. Without it (no farmer) there is no forage.
	void StartDay(int32 InDay, int32 InSeed, bool bInRainedYesterday, TOptional<FIntPoint> InFarmerTile);

	const TMap<FIntPoint, EForageKind>& GetForage() const { return Forage; }
	const TMap<FIntPoint, int32>& GetFelled() const { return Felled; }
	const UTileWorldSubsystem* GetTileWorld() const { return TileWorld.Get(); }
	const UResourceSubsystem* GetResources() const { return Resources.Get(); }

	void CaptureTo(FSavedWild& OutSaved) const;

	// After the tiles, resources and placed things of the save are back.
	void Restore(const FSavedWild& InSaved, int32 InDay);

public:
	FOnWildChanged OnWildChanged;

private:
	void Unbind();
	void HandleTileChanged(const FTileChange& InChange);
	void HandleResourcesChanged(TConstArrayView<FIntPoint> InTiles);
	void HandleWorldReset();

	// Brings the tree that was felled on this day to the size it has today. With bInMayComeUp false a tree that is not
	// there yet waits for the next morning: during a load nobody knows where the farmer will stand. False when there is nothing more to remember:
	// it is grown, or the tile is used for something else.
	bool GrowTree(const FIntPoint& InTile, int32 InFelledDay, bool bInMayComeUp, TOptional<FIntPoint> InFarmerTile);

	void SpawnForage(int32 InSeed, bool bInRainedYesterday, const FIntPoint& InCentre);
	// Clay also lies on sand: that is what the shores are made of.
	bool CanLieOn(const FIntPoint& InTile, EForageKind InKind) const;
	bool IsNextToTree(const FIntPoint& InTile) const;
	bool IsNextToWater(const FIntPoint& InTile) const;

private:
	TMap<FIntPoint, int32> Felled;
	TMap<FIntPoint, int32> Picked;
	TMap<FIntPoint, EForageKind> Forage;
	int32 Today = 1;

	UPROPERTY(Transient)
	TObjectPtr<AWildVisuals> Visuals;

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UResourceSubsystem> Resources;
};
