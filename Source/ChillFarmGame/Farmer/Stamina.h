#pragma once

#include "CoreMinimal.h"

// The farmer's stamina: a plain rule, no state of its own. Something holds the current value and
// calls these; the rules never touch the world or the player.
namespace Stamina
{
	// A full day's stamina.
	inline constexpr int32 Max = 100;

	// Spend InCost, counting a negative cost as 0. Only spends when there is enough, and says
	// whether it did. InOutStamina is never taken below 0.
	CHILLFARMGAME_API bool Spend(int32& InOutStamina, int32 InCost);

	// Eat InAmount stamina, counting a negative amount as 0. Never goes above Max.
	CHILLFARMGAME_API void Eat(int32& InOutStamina, int32 InAmount);

	// The stamina a full night gives, from the hour the farmer falls asleep (a clock hour from 6
	// to 26, where 26 is 2:00 at night). Up to and including midnight is a full rest, later is less.
	CHILLFARMGAME_API int32 GetMorningStamina(float InBedHour);
}
