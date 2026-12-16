#include "IncomeTax.h"

namespace IncomeTax
{
	int32 TaxFor(int32 InIncome)
	{
		const int32 Income = FMath::Max(InIncome, 0);

		const int32 MidSlice = FMath::Max(FMath::Min(Income, HighSlice) - FreeSlice, 0);
		const int32 HighPart = FMath::Max(Income - HighSlice, 0);

		// Each slice rounds down on its own, so the remainders of both slices are lost.
		const int32 MidTax = MidSlice * MidRatePercent / 100;
		const int32 HighTax = HighPart * HighRatePercent / 100;
		return MidTax + HighTax;
	}
}
