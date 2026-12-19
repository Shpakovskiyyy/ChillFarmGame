#pragma once

#include "CoreMinimal.h"

// Which background scene the main menu shows. Pure rule, so it can be tested without a level.
namespace MenuSceneRules
{
	// The scene to show: an index 0..InCount-1 drawn from InSeed, the same for the same seed. It is never
	// InLastIndex (the scene shown the last time) while there is another scene to choose; an InLastIndex
	// outside the range means "none shown yet". INDEX_NONE when there are no scenes.
	CHILLFARMGAME_API int32 PickScene(int32 InCount, int32 InSeed, int32 InLastIndex);
}
