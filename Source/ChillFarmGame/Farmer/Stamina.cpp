#include "Stamina.h"

namespace Stamina
{
	void Eat(int32& InOutStamina, int32 InAmount)
	{
		InOutStamina = FMath::Clamp(InOutStamina, 0, Max) + FMath::Max(InAmount, 0);
		InOutStamina = FMath::Min(InOutStamina, Max);
	}

	int32 GetMorningStamina(float InBedHour)
	{
		constexpr float MidnightHour = 24.f;
		constexpr float LateBedLatestHour = 26.f;
		constexpr int32 LateBedStaminaPercent = 75;

		if (InBedHour <= MidnightHour) return Max;
		if (InBedHour < LateBedLatestHour) return Max * LateBedStaminaPercent / 100;
		return Max / 2;
	}
}
