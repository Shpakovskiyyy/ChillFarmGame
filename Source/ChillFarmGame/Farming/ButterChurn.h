#pragma once

#include "CoreMinimal.h"

// How much butter a batch of milk makes. Pure arithmetic on litres, so nothing is saved and the
// same batch always gives the same answer.
namespace ButterChurn
{
	// Litres of milk that go into one butter.
	inline constexpr int32 LitresPerButter = 3;

	// Seconds one butter takes to churn.
	inline constexpr int32 SecondsPerButter = 20;

	// How many butters a batch makes: every full LitresPerButter, negative litres count as 0.
	CHILLFARMGAME_API int32 Butter(int32 InLitres);

	// Litres left over after churning, the part below a full butter: 10 litres make 3 butters
	// and leave 1. Negative litres count as 0.
	CHILLFARMGAME_API int32 Leftover(int32 InLitres);

	// Seconds to churn the butters this batch makes: Butter times SecondsPerButter.
	CHILLFARMGAME_API int32 Seconds(int32 InLitres);
}
