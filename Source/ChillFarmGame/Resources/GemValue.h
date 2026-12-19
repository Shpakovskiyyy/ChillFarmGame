#pragma once

#include "CoreMinimal.h"

// What a gem is worth. Pure rule: the value follows from the gem's carats and clarity alone.
namespace GemValue
{
	// The price of one carat at clarity 0.
	inline constexpr int32 PricePerCarat = 50;

	// The highest clarity a gem can have.
	inline constexpr int32 MaxClarity = 3;

	// The value of a gem: carats * PricePerCarat * (clarity + 1), clarity clamped to 0..MaxClarity,
	// negative carats count as 0.
	CHILLFARMGAME_API int32 Value(int32 InCarats, int32 InClarity);
}
