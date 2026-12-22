#pragma once

#include "CoreMinimal.h"

#include "ToolWear.h"

#include "MineRun.generated.h"

// One rock in the mine, as the save stores it. At global scope: the header tool cannot reflect a
// type declared inside a namespace.
USTRUCT()
struct FMineSavedRock
{
	GENERATED_BODY()

	// How big the rock is; the rules (OreHits) clamp it when they work out the hits.
	UPROPERTY() int32 Size = 1;

	// A gem rock's carats; a plain rock has 0, so GemValue::Value gives it 0 and no kind flag is
	// needed.
	UPROPERTY() int32 Carats = 0;
	UPROPERTY() int32 Clarity = 0;

	// Strikes taken so far.
	UPROPERTY() int32 Hits = 0;

	// Whether the rock is broken. A broken rock takes no more strikes.
	UPROPERTY() bool bBroken = false;
};

// What the mine holds: the rock list and the clay dug so far. Saved as tagged properties, so a save
// made before a field existed loads with that field's default.
USTRUCT()
struct FMineRunSave
{
	GENERATED_BODY()

	// The rocks in index order; an index is the array position.
	UPROPERTY() TArray<FMineSavedRock> Rocks;

	// How much clay the farmer has dug.
	UPROPERTY() int32 Clay = 0;
};

// A visit to the mine: the rocks waiting to be struck, the haul of broken gem rocks, and the clay
// dug. A plain class, no world: Strike takes the pick as a parameter and the rules (OreHits,
// GemValue, ClayDig) decide the numbers.
class CHILLFARMGAME_API FMineRun
{
public:
	// Adds a plain rock of the given size; returns its index (the array position).
	int32 AddRock(int32 InSize);

	// Adds a gem rock; returns its index. Carats and clarity are stored as given; GemValue::Value
	// clamps them when the haul is worked out.
	int32 AddGemRock(int32 InSize, int32 InCarats, int32 InClarity);

	// One strike on a rock with a pick of InPickTier. Returns true only on the strike that breaks
	// the rock. A broken pick (InWear.IsBroken()), a broken rock or an out-of-range index does
	// nothing and wears nothing.
	bool Strike(int32 InIndex, int32 InPickTier, FToolWear& InWear);

	// The sum of GemValue::Value over the broken gem rocks.
	int32 HaulValue() const;

	// Adds one dig of clay (ClayDig::Clay) to the count and returns what was dug.
	int32 DigClay(int32 InShovelLevel, bool bNearWater);

	// How much clay has been dug.
	int32 ClayCount() const { return Clay; }

	// Copies the current state into the save struct.
	void Capture(FMineRunSave& OutSave) const;

	// Replaces the state with the saved one (loading a save). Indices are restored by array
	// position.
	void Apply(const FMineRunSave& InSave);

private:
	TArray<FMineSavedRock> Rocks;
	int32 Clay = 0;
};
