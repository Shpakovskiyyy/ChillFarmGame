#pragma once

#include "CoreMinimal.h"

// Short number text for UI: small numbers stay as they are, thousands get "k" and millions "M"
// with one decimal digit cut off (not rounded). A ".0" is left out and negatives get a minus.
namespace ShortNumberText
{
	CHILLFARMGAME_API FString Format(int32 InValue);
}
