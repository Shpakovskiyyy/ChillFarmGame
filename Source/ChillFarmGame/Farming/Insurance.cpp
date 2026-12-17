#include "Insurance.h"

namespace Insurance
{
	int32 Payout(int32 InLoss, bool bInInsured)
	{
		if (!bInInsured || InLoss <= 0) return 0;
		return FMath::Min(InLoss * PayoutPercent / 100, PayoutCap);
	}
}
