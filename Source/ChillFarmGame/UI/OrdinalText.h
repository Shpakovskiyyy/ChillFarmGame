#pragma once

#include "CoreMinimal.h"

// English ordinal words for a number: 1st, 2nd, 3rd, 4th ... 11th. A pure rule: it takes a number
// and returns text, and knows nothing about the world.
namespace OrdinalText
{
	// The usual English rule: st, nd, rd, th, with 11, 12 and 13 taking th.
	CHILLFARMGAME_API FString Format(int32 InNumber);
}
