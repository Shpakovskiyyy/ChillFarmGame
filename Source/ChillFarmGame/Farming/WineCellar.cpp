#include "WineCellar.h"

namespace WineCellar
{
	int32 Value(int32 InBasePrice, int32 InDays)
	{
		if (InBasePrice <= 0) return 0;

		const int32 Steps = FMath::Max(0, InDays) / DaysPerStep;
		const int32 BonusPercent = FMath::Min(Steps * PercentPerStep, MaxBonusPercent);
		return InBasePrice * (100 + BonusPercent) / 100;
	}
}
