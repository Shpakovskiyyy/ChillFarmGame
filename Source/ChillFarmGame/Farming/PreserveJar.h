#pragma once

#include "CoreMinimal.h"

// One jar of preserves on the shelf. A pure rule: nothing owns a jar yet, and nothing here touches
// the world, so a spec can wire one with a plain struct.
struct FPreserveJar
{
	bool bFull = false;
	int32 NightsLeft = 0;
	int32 BasePrice = 0;
};

namespace PreserveJar
{
	// How many nights a full jar takes to be ready.
	inline constexpr int32 Nights = 3;

	// The bonus a finished jar earns over its base price.
	inline constexpr int32 Bonus = 50;

	// What preserves made from something of this price sell for: BasePrice * 2 + Bonus, 0 without a price.
	CHILLFARMGAME_API int32 GetValue(int32 InBasePrice);

	// Puts fruit into an empty jar that has a base price above 0, ready in Nights nights.
	// Returns whether the jar was filled.
	CHILLFARMGAME_API bool Fill(FPreserveJar& InOutJar, int32 InBasePrice);

	// Counts a full jar down by one night; an empty jar does not change.
	CHILLFARMGAME_API void PassNight(FPreserveJar& InOutJar);

	// Whether a jar is full and finished.
	CHILLFARMGAME_API bool IsReady(const FPreserveJar& InJar);

	// Takes a finished jar off the shelf and empties it, returning GetValue of its base price.
	// An unfinished jar changes nothing and returns 0.
	CHILLFARMGAME_API int32 TakeOut(FPreserveJar& InOutJar);
}
