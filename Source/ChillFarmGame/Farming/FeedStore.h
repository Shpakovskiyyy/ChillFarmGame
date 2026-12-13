#pragma once

#include "CoreMinimal.h"

// How much feed the animals eat from the feed store. Pure rules over plain counts: they take numbers
// and return numbers and never touch the world, so nothing here is saved or tied to a level yet.
namespace FeedStore
{
	// Feeds one unit per animal while the store lasts and returns how many were fed. A negative
	// animal count counts as 0, so nothing is taken and the store does not change.
	CHILLFARMGAME_API int32 Feed(int32& InOutStore, int32 InAnimals);

	// How many whole days the store lasts at this many animals: store / animals rounded down,
	// and 0 when there are no animals.
	CHILLFARMGAME_API int32 GetDaysLeft(int32 InStore, int32 InAnimals);
}
