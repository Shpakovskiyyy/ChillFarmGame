#pragma once

#include "CoreMinimal.h"

// Progress towards one quest goal: how much of the target is done. A pure counter; nothing here
// knows what the goal is or what completes it in the world.
struct CHILLFARMGAME_API FQuestProgress
{
	int32 Target = 1;
	int32 Progress = 0;

	// The target is clamped to at least 1, so Fraction can never divide by zero.
	explicit FQuestProgress(int32 InTarget);

	// Adds to the progress, ignoring an amount of 0 or less and never going past the target.
	void Advance(int32 InAmount);

	bool IsComplete() const;

	// Progress divided by target, in 0..1.
	float Fraction() const;
};
