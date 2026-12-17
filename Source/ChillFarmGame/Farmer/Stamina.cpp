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
		if (InBedHour <= 24.f) return Max;
		if (InBedHour < 26.f) return Max * 3 / 4;
		return Max / 2;
	}
}
