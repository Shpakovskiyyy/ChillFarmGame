#pragma once

#include "CoreMinimal.h"

// What a storm insurance policy pays for a loss. Pure data in, number out: it never touches the
// world, so a spec can check it without a level.
namespace Insurance
{
	// The share of an insured loss that is paid, per cent.
	inline constexpr int32 PayoutPercent = 80;

	// The most one policy ever pays, whatever the loss.
	inline constexpr int32 PayoutCap = 2000;

	// What one claim pays: PayoutPercent of the loss, rounded down and capped at PayoutCap when
	// insured; 0 when uninsured or when the loss is 0 or less.
	CHILLFARMGAME_API int32 Payout(int32 InLoss, bool bInInsured);
}
