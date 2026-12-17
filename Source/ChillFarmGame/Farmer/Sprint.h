#pragma once

#include "CoreMinimal.h"

// Pure rule for sprinting: it takes the farmer's energy and whether they want to sprint, and
// returns the new energy and the speed multiplier for this step. It never touches the world.
// Sprinting uses up the day's energy, so nothing gives it back here: only the night and food do.
namespace Sprint
{
	// Energy needed at the start of a step to sprint at all.
	inline constexpr float MinSprintStamina = 10.f;

	// The speed multiplier while sprinting.
	inline constexpr float SprintSpeedMultiplier = 1.6f;

	// Energy drained per second while sprinting.
	inline constexpr float SprintDrainPerSecond = 0.5f;

	struct FSprintResult
	{
		float Stamina = 0.f;
		float SpeedMultiplier = 1.f;
	};

	// One step of the rule. A negative InStamina counts as 0. Sprinting needs at least
	// MinSprintStamina at the start of the step; then the multiplier is SprintSpeedMultiplier
	// and stamina drains by SprintDrainPerSecond * InDeltaSeconds, never below 0. Otherwise the
	// multiplier is 1 and stamina stays as it is.
	CHILLFARMGAME_API FSprintResult Step(float InStamina, bool bInWantsSprint, float InDeltaSeconds);
}
