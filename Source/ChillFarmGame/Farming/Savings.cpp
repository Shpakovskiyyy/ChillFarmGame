#include "Savings.h"

namespace Savings
{
	int32 DailyInterest(int32 InBalance)
	{
		if (InBalance <= 0) return 0;
		return FMath::Min(InBalance * DailyInterestPercent / 100, DailyInterestCap);
	}

	int32 Compound(int32 InBalance, int32 InDays)
	{
		int32 Balance = InBalance;
		for (int32 Day = 0; Day < InDays; ++Day)
		{
			Balance += DailyInterest(Balance);
		}
		return Balance;
	}
}
