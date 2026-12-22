#include "AnimalCare.h"

namespace AnimalCare
{
	int32 AfterNight(int32 InHappiness, const FAnimalNight& InNight)
	{
		int32 Delta = 0;
		Delta += InNight.bFed ? FedHappinessGain : -NotFedHappinessLoss;
		if (InNight.bPetted) Delta += PettedHappinessGain;
		if (InNight.bInRain) Delta -= RainHappinessLoss;
		return FMath::Clamp(InHappiness + Delta, 0, MaxHappiness);
	}

	int32 GetEggs(int32 InHappiness, bool bInFed)
	{
		if (!bInFed) return 0;
		return InHappiness >= TwoEggHappiness ? TwoEggLayCount : 1;
	}
}
