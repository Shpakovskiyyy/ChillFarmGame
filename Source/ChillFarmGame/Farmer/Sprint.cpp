#include "Sprint.h"

namespace Sprint
{
	FSprintResult Step(float InStamina, bool bInWantsSprint, float InDeltaSeconds)
	{
		const float Stamina = FMath::Clamp(InStamina, 0.f, MaxStamina);
		FSprintResult Result;

		if (bInWantsSprint && Stamina >= MinSprintStamina)
		{
			Result.Stamina = FMath::Max(0.f, Stamina - SprintDrainPerSecond * InDeltaSeconds);
			Result.SpeedMultiplier = SprintSpeedMultiplier;
		}
		else
		{
			Result.Stamina = FMath::Min(MaxStamina, Stamina + RecoverPerSecond * InDeltaSeconds);
			Result.SpeedMultiplier = 1.f;
		}
		return Result;
	}
}
