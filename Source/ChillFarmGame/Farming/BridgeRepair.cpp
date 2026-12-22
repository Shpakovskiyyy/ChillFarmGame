#include "BridgeRepair.h"

namespace BridgeRepair
{
	namespace
	{
		// Damage is a percentage: never below nothing, never above all of it.
		int32 ClampDamage(int32 InDamage)
		{
			return FMath::Clamp(InDamage, 0, 100);
		}

		// Halves-up rounding is for percentages; this is a plain ceiling, so a partial unit
		// costs one whole unit.
		int32 CeilingDiv(int32 Value, int32 Divisor)
		{
			return (Value + Divisor - 1) / Divisor;
		}
	}

	int32 Wood(int32 InDamage)
	{
		return CeilingDiv(ClampDamage(InDamage), DamagePerWood);
	}

	int32 Stone(int32 InDamage)
	{
		return CeilingDiv(ClampDamage(InDamage), DamagePerStone);
	}
}
