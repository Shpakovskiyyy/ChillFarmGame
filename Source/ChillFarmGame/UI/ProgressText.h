#pragma once

#include "CoreMinimal.h"

// A pure rule: "current / max" progress text. The current value is clamped to 0..max, and a max of
// 0 or less always shows "0 / 0". Nothing in the game uses it yet.
namespace ProgressText
{
	CHILLFARMGAME_API FString Format(int32 InCurrent, int32 InMax);
}
