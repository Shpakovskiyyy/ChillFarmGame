#pragma once

#include "CoreMinimal.h"

// Which tiles an upgraded tool works. Pure rules over a target, a facing and a level: no world,
// no state, nothing to save.
namespace ToolArea
{
	// Tiles an upgraded tool works, in order. InFacing is a unit axis direction (1,0), (-1,0),
	// (0,1) or (0,-1); any other value gives only the target. InLevel is clamped to 0..3.
	//   Level 0: the target.
	//   Levels 1 and 2: a line of 3 and 5 tiles starting at the target, going along InFacing.
	//   Level 3: three rows along InFacing (d = 0..2), each with s = -1, 0, 1 across:
	//            Target + InFacing * d + Side * s, where Side = (-InFacing.Y, InFacing.X).
	//            Ordered by d, then s.
	CHILLFARMGAME_API TArray<FIntPoint> Get(const FIntPoint& InTarget, const FIntPoint& InFacing, int32 InLevel);
}
