#pragma once

#include "CoreMinimal.h"

// What smoking adds to a raw good's value. The more hours in the smokehouse, the more it is worth:
// the value climbs in steps at 4 and 12 hours. Nothing is stored; the value is a pure function of
// the raw value and the hours.
namespace SmokeHouse
{
	// The hours at which the value steps up: 4 hours pays raw * 3 / 2, 12 hours pays raw * 2.
	inline constexpr int32 HalfBonusHours = 4;
	inline constexpr int32 DoubleBonusHours = 12;

	// The value of a smoked good. Under HalfBonusHours hours the value is the raw value; from
	// HalfBonusHours hours it is raw * 3 / 2 (whole numbers); from DoubleBonusHours hours it is
	// raw * 2. A negative raw value counts as 0.
	CHILLFARMGAME_API int32 Value(int32 InRawValue, int32 InHours);
}
