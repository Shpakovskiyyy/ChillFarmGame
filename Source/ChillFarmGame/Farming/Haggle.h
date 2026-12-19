#pragma once

#include "CoreMinimal.h"

// What a buyer pays after haggling. A pure rule: charm buys at most a fifth off the asking price,
// and a negative asking counts as free.
namespace Haggle
{
	// The charm that turns into one percent of discount.
	inline constexpr int32 CharmPerPercent = 2;

	// The most a buyer pays off, per cent, however much charm the farmer has.
	inline constexpr int32 MaxDiscountPercent = 20;

	// The price after haggling: asking minus asking * percent / 100, where the percent is
	// Charm * CharmPerPercent clamped to 0..MaxDiscountPercent. Negative asking counts as 0.
	CHILLFARMGAME_API int32 Price(int32 InAsking, int32 InCharm);
}
