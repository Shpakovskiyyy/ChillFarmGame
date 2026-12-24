#pragma once

#include "CoreMinimal.h"

// A delivery bundle: how many of each item are required, and how many are already given.
// A pure rule: it holds its own state and never touches the world. VillageCollections
// builds it from what FVillageLife has saved.
struct CHILLFARMGAME_API FBundle
{
	// Item id to how many of it the bundle requires. An item with no entry here is not wanted.
	TMap<int32, int32> Required;

	// Item id to how many of it have been given so far.
	TMap<int32, int32> Given;

	// Accepts at most what is still missing of that item and returns how many were accepted.
	// An item that is not required, or a count of 0 or less, is accepted 0 times.
	int32 Deposit(int32 InItem, int32 InCount);

	// Whether every required item has been given at least as many times as required.
	// A bundle with nothing required is complete.
	bool IsComplete() const;

	// How many more of that item the bundle still wants, never below 0.
	int32 Missing(int32 InItem) const;
};
