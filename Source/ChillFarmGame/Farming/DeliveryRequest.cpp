#include "DeliveryRequest.h"

namespace DeliveryRequest
{
	int32 GetReward(int32 InUnitPrice, int32 InCount)
	{
		if (InUnitPrice <= 0 || InCount <= 0) return 0;
		// Total x RewardPercent / 100 in integer maths; adding half the divisor before the
		// truncating division rounds halves up for a positive total.
		const int64 Total = static_cast<int64>(InUnitPrice) * InCount;
		return static_cast<int32>((Total * RewardPercent + 50) / 100);
	}

	bool IsExpired(int32 InStartDay, int32 InDurationDays, int32 InToday)
	{
		return InToday >= InStartDay + InDurationDays;
	}

	bool CanDeliver(int32 InHave, int32 InCount)
	{
		return InCount > 0 && InHave >= InCount;
	}
}
