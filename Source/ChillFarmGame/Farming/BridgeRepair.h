#pragma once

#include "CoreMinimal.h"

// What a bridge repair costs, as a pure rule over the bridge's damage. Damage means the same thing
// wherever it comes from and is always clamped to 0..100 before a cost is worked out.
namespace BridgeRepair
{
	// The cost in wood: damage / 5 rounded up, so any damage above a multiple of 5 pays one more.
	CHILLFARMGAME_API int32 Wood(int32 InDamage);

	// The cost in stone: damage / 20 rounded up.
	CHILLFARMGAME_API int32 Stone(int32 InDamage);
}
