#pragma once

#include "CoreMinimal.h"

#include "Gathering.generated.h"

// Plain state behind the gathering rules: when something was last collected, so the pure rules in
// BerryRegrowth, SapTap and CrabPot can say how much has built up. Bushes and pots are keyed by
// tile; there is one sap tank for all tapped trees. Forage holds no state: it is decided by the
// season and yesterday's rain alone.

USTRUCT()
struct FSavedGatheringBush
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	// The day the bush was last picked (or added), so regrowth is measured from here.
	UPROPERTY()
	int32 LastPickDay = 0;
};

USTRUCT()
struct FSavedGatheringPot
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Coordinates = FIntPoint::ZeroValue;

	// Bait the pot started with; unused bait is carried by the live state, not here.
	UPROPERTY()
	int32 Bait = 0;

	// The day the pot was last collected (or set).
	UPROPERTY()
	int32 LastCollectDay = 0;
};

USTRUCT()
struct FSavedGathering
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FSavedGatheringBush> Bushes;

	UPROPERTY()
	TArray<FSavedGatheringPot> Pots;

	// The one sap tank: how many trees are tapped and the day the count restarts from.
	UPROPERTY()
	int32 SapTrees = 0;

	UPROPERTY()
	int32 SapRestartDay = 0;
};

// Live pot entry next to the map: bait left plus the day the count restarts from.
struct FGatheringPotEntry
{
	int32 Bait = 0;
	int32 LastCollectDay = 0;
};

class CHILLFARMGAME_API FGathering
{
public:
	// Counts as picked that day.
	void AddBush(const FIntPoint& InTile, int32 InDay);

	// The berries the bush has grown since it was last picked; restarts only when it returned more
	// than 0. A tile with no bush gives 0.
	int32 PickBush(const FIntPoint& InTile, int32 InDay);

	// Replaces the tree count and restarts the sap count from that day.
	void SetTaps(int32 InTrees, int32 InDay);

	// The litres in the tank; restarts from that day only when it returned more than 0.
	int32 CollectSap(int32 InDay);

	// Sets a pot with InBait, restarting the count from that day.
	void SetPot(const FIntPoint& InTile, int32 InBait, int32 InDay);

	// The crabs in the pot; keeps the unused bait and restarts from that day. A tile with no pot
	// gives 0.
	int32 CollectPot(const FIntPoint& InTile, int32 InDay);

	// The forage that spawns today: the season of the day plus a bonus if it rained yesterday.
	// Stateless, like the weather.
	int32 ForageToday(int32 InDay, bool bRainedYesterday) const;

	// Writes the plain state into the save struct.
	void Capture(FSavedGathering& OutSave) const;

	// Replaces the state with the save.
	void Load(const FSavedGathering& InSave);

private:
	// tile -> the day the bush was last picked (or added)
	TMap<FIntPoint, int32> BushLastPickDay;

	// tile -> live pot entry
	TMap<FIntPoint, FGatheringPotEntry> Pots;

	int32 SapTrees = 0;
	int32 SapRestartDay = 0;
};
