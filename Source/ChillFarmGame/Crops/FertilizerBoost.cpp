#include "FertilizerBoost.h"

namespace FertilizerBoost
{
	const int32 GradePercent[] = { 100, 110, 125, 150 };

	int32 GrowthPercent(int32 InGrade)
	{
		return GradePercent[FMath::Clamp(InGrade, 0, NumGrades - 1)];
	}

	int32 GrowthDays(int32 InBaseDays, int32 InGrade)
	{
		const int32 Percent = GrowthPercent(InGrade);
		const int32 Days = (FMath::Max(InBaseDays, 0) * 100 + Percent - 1) / Percent;
		return FMath::Max(Days, 1);
	}
}
