#pragma once

#include "CoreMinimal.h"

// What a finished contract pays. Delivered at least ordered pays the whole reward; less pays the
// reward's share, then halved. Whole numbers throughout, so the answer never changes with a seed.
namespace ContractPayout
{
	CHILLFARMGAME_API int32 Payout(int32 InReward, int32 InOrdered, int32 InDelivered);
}
