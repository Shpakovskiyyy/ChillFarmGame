#pragma once

#include "CoreMinimal.h"

// The farmer's stamina: plain rules, no state of their own. The energy itself is an attribute of the
// farmer's ability system (UFarmerComponent::ChangeEnergy), which also spends it.
namespace Stamina
{
	// A full day's stamina.
	inline constexpr int32 Max = 100;

	// Not used yet: there is no food item. Eat InAmount stamina, counting a negative amount as 0. Never goes above Max.
	CHILLFARMGAME_API void Eat(int32& InOutStamina, int32 InAmount);

	// The stamina a full night gives, from the hour the farmer falls asleep (a clock hour from 6
	// to 26, where 26 is 2:00 at night). Up to and including midnight is a full rest, later is less.
	// Out of Max: UFarmerComponent::RunNight takes the same share of the farmer's maximum energy.
	CHILLFARMGAME_API int32 GetMorningStamina(float InBedHour);
}
