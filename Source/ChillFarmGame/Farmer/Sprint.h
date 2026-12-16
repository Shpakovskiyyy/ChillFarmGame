#pragma once

#include "CoreMinimal.h"

// Pure rule for sprinting: it takes the farmer's stamina and whether they want to sprint, and
// returns the new stamina and the speed multiplier for this step. It never touches the world.
namespace Sprint
{
	// Stamina needed at the start of a step to sprint at all.
	inline constexpr float MinSprintStamina = 10.f;

	// The speed multiplier while sprinting.
	inline constexpr float SprintSpeedMultiplier = 1.6f;

	// Stamina drained per second while sprinting.
	inline constexpr float SprintDrainPerSecond = 5.f;

	// Stamina recovered per second when not sprinting.
	inline constexpr float RecoverPerSecond = 2.f;

	// Stamina never goes above this.
	inline constexpr float MaxStamina = 100.f;

	struct FSprintResult
	{
		float Stamina = 0.f;
		float SpeedMultiplier = 1.f;
	};

	// One step of the rule. InStamina is clamped to 0..MaxStamina. Sprinting needs at least
	// MinSprintStamina at the start of the step; then the multiplier is SprintSpeedMultiplier
	// and stamina drains by SprintDrainPerSecond * InDeltaSeconds, never below 0. Otherwise the
	// multiplier is 1 and stamina recovers by RecoverPerSecond * InDeltaSeconds, never above
	// MaxStamina.
	CHILLFARMGAME_API FSprintResult Step(float InStamina, bool bInWantsSprint, float InDeltaSeconds);
}
