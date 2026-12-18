#include "ContractPayout.h"

namespace ContractPayout
{
	int32 Payout(int32 InReward, int32 InOrdered, int32 InDelivered)
	{
		if (InOrdered <= 0) return 0;
		const int32 Delivered = FMath::Max(InDelivered, 0);
		if (Delivered >= InOrdered) return InReward;
		const int32 Share = InReward * Delivered / InOrdered;
		return Share / 2;
	}
}
