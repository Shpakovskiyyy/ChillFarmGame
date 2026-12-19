#include "CheeseAging.h"

namespace CheeseAging
{
	const int32 GradeFirstDays[] = { 7, 14, 28 };

	int32 Grade(int32 InDays)
	{
		const int32 Days = FMath::Max(InDays, 0);

		int32 Result = 0;
		for (int32 Index = 0; Index < NumGradeFirstDays; ++Index)
		{
			if (Days >= GradeFirstDays[Index]) ++Result;
		}
		return Result;
	}
}
