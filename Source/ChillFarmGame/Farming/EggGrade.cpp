#include "EggGrade.h"

namespace EggGrade
{
	int32 Grade(int32 InGrams)
	{
		const auto Grams = FMath::Max(InGrams, 0);
		int32 Result = 0;
		for (int32 i = 1; i < UE_ARRAY_COUNT(GradeFirstGrams); ++i) if (Grams >= GradeFirstGrams[i]) Result = i;
		return Result;
	}

	int32 Price(int32 InGrams, bool bGolden)
	{
		const auto Base = PricePerGrade[Grade(InGrams)];
		return bGolden ? Base * 2 : Base;
	}
}
