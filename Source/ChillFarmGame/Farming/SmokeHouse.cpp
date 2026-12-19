#include "SmokeHouse.h"

namespace SmokeHouse
{
	int32 Value(int32 InRawValue, int32 InHours)
	{
		const int32 Raw = FMath::Max(InRawValue, 0);
		if (InHours >= DoubleBonusHours) return Raw * 2;
		if (InHours >= HalfBonusHours) return Raw * 3 / 2;
		return Raw;
	}
}
