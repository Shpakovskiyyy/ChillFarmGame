#include "Sprint.h"

namespace Sprint
{
	FSprintResult Step(float InStamina, bool bInWantsSprint, float InDeltaSeconds)
	{
		FSprintResult Result;
		Result.Stamina = FMath::Max(InStamina, 0.f);
		if (!bInWantsSprint || Result.Stamina < MinSprintStamina) return Result;

		Result.Stamina = FMath::Max(0.f, Result.Stamina - SprintDrainPerSecond * InDeltaSeconds);
		Result.SpeedMultiplier = SprintSpeedMultiplier;
		return Result;
	}
}
