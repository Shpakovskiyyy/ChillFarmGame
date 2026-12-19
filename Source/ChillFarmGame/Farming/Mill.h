#pragma once

#include "CoreMinimal.h"

// How much flour a batch of wheat yields at the mill. Pure rule: no world, no state.
namespace Mill
{
	// Every 3 wheat make 2 flour.
	inline constexpr int32 WheatPerBatch = 3;
	inline constexpr int32 FlourPerBatch = 2;

	struct FMillResult
	{
		int32 Flour = 0;
		int32 Leftover = 0;
	};

	// Grinds the wheat: full sets of 3 become 2 flour each, the rest is leftover.
	// Negative counts as 0.
	CHILLFARMGAME_API FMillResult Grind(int32 InWheat);
}
