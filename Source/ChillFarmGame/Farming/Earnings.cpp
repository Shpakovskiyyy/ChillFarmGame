#include "Earnings.h"

void FEarningsLedger::Add(int32 InDay, int32 InAmount)
{
	if (InDay < 1 || InAmount <= 0) return;

	int32& Total = Totals.FindOrAdd(InDay);
	Total += InAmount;
}

int32 FEarningsLedger::TotalFor(int32 InDay) const
{
	const int32* Found = Totals.Find(InDay);
	return Found ? *Found : 0;
}

int32 FEarningsLedger::TotalBetween(int32 InFirstDay, int32 InLastDay) const
{
	if (InFirstDay > InLastDay) return 0;

	int32 Sum = 0;
	for (int32 Day = InFirstDay; Day <= InLastDay; ++Day) Sum += TotalFor(Day);
	return Sum;
}

int32 FEarningsLedger::BestDay() const
{
	int32 Result = 0;
	int32 BestTotal = 0;
	// TMap order is not guaranteed, so ties go to the earlier day by comparing keys.
	for (const auto& Pair : Totals)
	{
		if (Pair.Value > BestTotal || (Pair.Value == BestTotal && Pair.Key < Result))
		{
			BestTotal = Pair.Value;
			Result = Pair.Key;
		}
	}
	return Result;
}
