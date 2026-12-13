#pragma once

#include "CoreMinimal.h"

// What a villager pays and when a delivery order stops being valid. Pure rules over plain
// numbers: they touch no world state, so the same inputs always give the same answer.
namespace DeliveryRequest
{
	// A villager pays this many percent of (unit price x count).
	inline constexpr int32 RewardPercent = 150;

	// What delivering InCount items at unit price InUnitPrice pays: RewardPercent of the total,
	// halves rounding up; 0 when the price or the count is not above 0.
	CHILLFARMGAME_API int32 GetReward(int32 InUnitPrice, int32 InCount);

	// Whether the order is no longer wanted: an order lives InDurationDays days from its start
	// day, so it is expired once InToday reaches InStartDay + InDurationDays.
	CHILLFARMGAME_API bool IsExpired(int32 InStartDay, int32 InDurationDays, int32 InToday);

	// Whether the farmer can fill the order right now: the count must be above 0 and the
	// farmer must have at least that many in hand.
	CHILLFARMGAME_API bool CanDeliver(int32 InHave, int32 InCount);
}
