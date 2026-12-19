#pragma once

#include "CoreMinimal.h"

// Roman numeral text. A pure rule: it takes a number and gives text back, and never
// touches the world.
namespace RomanText
{
	// The standard Roman numeral for 1 to 3999. Any number outside that range,
	// including 0 and negative numbers, gives empty text.
	CHILLFARMGAME_API FString Format(int32 InNumber);
}
