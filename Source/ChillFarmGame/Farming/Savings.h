#pragma once

#include "CoreMinimal.h"

// What a bank account pays on its balance. Pure rules: they take a number and return a number,
// and never touch the world.
namespace Savings
{
	// Daily interest per cent of the balance.
	inline constexpr int32 DailyInterestPercent = 1;

	// The most interest one account can earn in a day, whatever the balance.
	inline constexpr int32 DailyInterestCap = 50;

	// The interest one balance earns in a day: DailyInterestPercent of it, rounded down, capped
	// at DailyInterestCap. A balance of 0 or less earns nothing.
	CHILLFARMGAME_API int32 DailyInterest(int32 InBalance);

	// Adds the daily interest once per day, recomputing from the new balance each day. Days of
	// 0 or less change nothing.
	CHILLFARMGAME_API int32 Compound(int32 InBalance, int32 InDays);
}
