#pragma once

#include "CoreMinimal.h"

// How good a wheel of cheese has become by age. Pure rule: it takes a number of days and answers,
// and never touches the world. Nothing is saved: the age is the day count the game keeps.
namespace CheeseAging
{
	// The first day each better grade begins, low to high. Grade 0 is any age before the first one.
	CHILLFARMGAME_API extern const int32 GradeFirstDays[];
	CHILLFARMGAME_API constexpr int32 NumGradeFirstDays = 3;

	// Which grade a cheese is in InDays old. Negative days count as 0 days.
	CHILLFARMGAME_API int32 Grade(int32 InDays);
}
