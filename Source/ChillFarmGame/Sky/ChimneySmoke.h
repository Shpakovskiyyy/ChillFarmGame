#pragma once

#include "CoreMinimal.h"

// How much smoke a chimney gives off. Pure rule: nothing in the game uses it yet.
namespace ChimneySmoke
{
	// The thinnest smoke a home chimney gives on a warm day.
	inline constexpr float WarmAmount = 0.2f;

	// The temperature at or below which a home chimney smokes fully.
	inline constexpr float ColdDegrees = 15.f;

	// 0 when nobody is home; otherwise a blend from WarmAmount at ColdDegrees or warmer up to
	// 1 at 0 or colder, linear in between.
	CHILLFARMGAME_API float Amount(float InTemperature, bool bHome);
}
