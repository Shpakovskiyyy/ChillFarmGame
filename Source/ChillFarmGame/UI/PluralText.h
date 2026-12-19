#pragma once

#include "CoreMinimal.h"

// Plural text for counts: the count, a space and the noun. A count of exactly 1 keeps the noun;
// any other count gets "es" if the noun ends in s, else "s".
namespace PluralText
{
	CHILLFARMGAME_API FString Format(int32 InCount, const FString& InNoun);
}
