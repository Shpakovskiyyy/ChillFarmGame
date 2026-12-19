#include "Hunger.h"

namespace Hunger
{
	int32 After(int32 InHunger, int32 InHours)
	{
		const auto HungerValue = FMath::Max(InHunger, 0);
		const auto Hours = FMath::Max(InHours, 0);
		return FMath::Clamp(HungerValue + Hours * PerHour, 0, Max);
	}

	int32 Eat(int32 InHunger, int32 InFood)
	{
		const auto HungerValue = FMath::Max(InHunger, 0);
		const auto Food = FMath::Max(InFood, 0);
		return FMath::Clamp(HungerValue - Food, 0, Max);
	}

	bool IsStarving(int32 InHunger)
	{
		return FMath::Max(InHunger, 0) >= StarveAt;
	}
}
