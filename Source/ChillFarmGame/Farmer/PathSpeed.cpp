#include "PathSpeed.h"

namespace PathSpeed
{
	float Multiplier(bool bOnPath, bool bBoots)
	{
		auto Value = BaseMultiplier;
		if (bOnPath) Value += PathBonus;
		if (bBoots) Value += BootsBonus;
		return Value;
	}
}
