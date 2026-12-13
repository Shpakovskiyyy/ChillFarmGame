#include "AnimalCare.h"

namespace AnimalCare
{
	int32 AfterNight(int32 InHappiness, const FAnimalNight& InNight)
	{
		int32 Delta = 0;
		Delta += InNight.bFed ? 5 : -15;
		if (InNight.bPetted) Delta += 3;
		if (InNight.bInRain) Delta -= 5;
		return FMath::Clamp(InHappiness + Delta, 0, 100);
	}

	int32 GetEggs(int32 InHappiness, bool bInFed)
	{
		if (!bInFed) return 0;
		return InHappiness >= 80 ? 2 : 1;
	}
}
