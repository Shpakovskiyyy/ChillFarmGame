#pragma once

#include "CoreMinimal.h"

// When nine ripe crops in a 3x3 square grow together into a giant one. The day decides it, not chance: every tenth
// morning. UCropSubsystem does the growing together and keeps each crop's place in the square.
namespace GiantCrop
{
	// The fewest mature crops in a square that can form a giant crop.
	inline constexpr int32 MatureInSquareNeeded = 9;

	// The day counts must be a positive multiple of this to form a giant crop.
	inline constexpr int32 DayEvery = 10;

	// The places in the square, numbered from 1 row by row.
	inline constexpr int32 Side = 3;
	inline constexpr int32 NumParts = Side * Side;

	// A giant crop gives this many times what its nine crops would have given.
	inline constexpr int32 YieldFactor = 2;

	// Whether a giant crop forms: at least MatureInSquareNeeded crops in the square are mature
	// and the day is a positive multiple of DayEvery. Negative counts count as 0.
	CHILLFARMGAME_API bool CanForm(int32 InMatureInSquare, int32 InDay);

	// Where a part (1 to NumParts) lies from the middle of the square.
	CHILLFARMGAME_API FIntPoint GetOffset(int32 InPart);
}
