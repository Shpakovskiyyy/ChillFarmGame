#pragma once

#include "CoreMinimal.h"

// How charged a held tool is, from how long it has been held. Pure rule: no world, no saving.
namespace ToolCharge
{
	// The charge level for a hold time: 0 below LowHoldSeconds, then LowLevel, HighLevel and
	// TopLevel as the hold reaches each of the hold times the rule names.
	CHILLFARMGAME_API int32 Level(float InHeldSeconds);
}
