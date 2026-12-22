#pragma once

#include "CoreMinimal.h"

// What a bridge repair costs, as a pure rule over the bridge's damage. Damage means the same thing
// wherever it comes from and is always clamped to 0..100 before a cost is worked out.
namespace BridgeRepair
{
	// Damage one wood repairs.
	inline constexpr int32 DamagePerWood = 5;

	// Damage one stone repairs.
	inline constexpr int32 DamagePerStone = 20;

	// The cost in wood: damage / DamagePerWood rounded up, so any damage above a multiple of
	// DamagePerWood pays one more.
	CHILLFARMGAME_API int32 Wood(int32 InDamage);

	// The cost in stone: damage / DamagePerStone rounded up.
	CHILLFARMGAME_API int32 Stone(int32 InDamage);
}
