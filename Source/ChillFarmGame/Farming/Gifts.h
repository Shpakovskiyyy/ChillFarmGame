#pragma once

#include "CoreMinimal.h"

// How a villager takes a gift. Pure rule: it takes the taste and the day and returns points, and
// never touches the world.
enum class EGiftTaste : uint8 { Loved, Liked, Neutral, Disliked };

namespace Gifts
{
	// The points one taste is worth on an ordinary day: Loved 8, Liked 4, Neutral 1, Disliked -4.
	// On a birthday every result is three times that.
	CHILLFARMGAME_API int32 GetPoints(EGiftTaste InTaste, bool bInBirthday);
}
