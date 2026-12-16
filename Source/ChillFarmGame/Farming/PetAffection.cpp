#include "PetAffection.h"

namespace PetAffection
{
	int32 Pet(int32 InLevel)
	{
		return FMath::Clamp(FMath::Clamp(InLevel, MinLevel, MaxLevel) + PetGain, MinLevel, MaxLevel);
	}

	int32 Neglect(int32 InLevel, int32 InDaysSincePetted)
	{
		const int32 PayingDays = FMath::Max(0, InDaysSincePetted - NeglectFreeDays);
		return FMath::Clamp(FMath::Clamp(InLevel, MinLevel, MaxLevel) - PayingDays * NeglectLossPerDay, MinLevel, MaxLevel);
	}
}
