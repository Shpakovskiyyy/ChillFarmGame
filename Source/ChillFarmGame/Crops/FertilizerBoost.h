#pragma once

#include "CoreMinimal.h"

// How much fertilizer speeds a crop up. Pure rule: it takes a grade and answers, and never
// touches the world. Grades outside 0..3 are clamped.
namespace FertilizerBoost
{
	// The growth speed of each grade, in percent of the normal speed. Index is the grade.
	CHILLFARMGAME_API extern const int32 GradePercent[];
	CHILLFARMGAME_API constexpr int32 NumGrades = 4;

	// The growth speed percent for a grade: 0, 1, 2, 3 give 100, 110, 125, 150. Below 0 counts
	// as grade 0, above 3 as grade 3.
	CHILLFARMGAME_API int32 GrowthPercent(int32 InGrade);

	// How many days a crop needs: the base days times 100 divided by the grade's speed percent,
	// rounded up, at least 1 day.
	CHILLFARMGAME_API int32 GrowthDays(int32 InBaseDays, int32 InGrade);
}
