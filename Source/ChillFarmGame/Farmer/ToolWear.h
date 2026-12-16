#pragma once

#include "CoreMinimal.h"

// Tool wear: a plain rule, no state of its own. Something holds a tool's durability and calls
// these; the rules never touch the world or the player.
struct CHILLFARMGAME_API FToolWear
{
	// The gold price of one missing durability point.
	inline static constexpr int32 GoldPerMissingPoint = 10;

	int32 Max = 100;
	int32 Durability = 100;

	// Starts full. Max is clamped to at least 1.
	explicit FToolWear(int32 InMax);

	// Take 1 durability and say whether it did. A broken tool (0 durability) does nothing.
	bool Use();

	// Whether the tool is out of durability.
	bool IsBroken() const;

	// The gold to make it full again: 10 for every missing point, 0 when full.
	int32 RepairCost() const;

	// Make it full again.
	void Repair();
};
