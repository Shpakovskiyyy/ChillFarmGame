#pragma once

#include "CoreMinimal.h"

// How charged a held tool is, from how long it has been held. Pure rule: no world, no saving.
namespace ToolCharge
{
	// The charge level for a hold time: 0 under 0.5 s, 1 from 0.5 s, 2 from 1.2 s, 3 from 2.0 s.
	CHILLFARMGAME_API int32 Level(float InHeldSeconds);
}
