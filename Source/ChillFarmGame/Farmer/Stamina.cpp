#include "Stamina.h"

namespace Stamina
{
	bool Spend(int32& InOutStamina, int32 InCost)
	{
		InOutStamina = FMath::Max(InOutStamina, 0);
		const int32 Cost = FMath::Max(InCost, 0);
		if (InOutStamina < Cost) return false;
		InOutStamina -= Cost;
		return true;
	}

	void Eat(int32& InOutStamina, int32 InAmount)
	{
		InOutStamina = FMath::Clamp(InOutStamina, 0, Max) + FMath::Max(InAmount, 0);
		InOutStamina = FMath::Min(InOutStamina, Max);
	}

	int32 GetMorningStamina(float InBedHour)
	{
		if (InBedHour <= 24.f) return Max;
		if (InBedHour < 26.f) return Max * 3 / 4;
		return Max / 2;
	}
}
