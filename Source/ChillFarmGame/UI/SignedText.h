#pragma once

#include "CoreMinimal.h"

// Signed change text for UI: positives get a plus sign, negatives keep their minus, zero is "0".
namespace SignedText
{
	CHILLFARMGAME_API FString Format(int32 InChange);
}
