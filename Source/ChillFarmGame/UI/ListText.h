#pragma once

#include "CoreMinimal.h"

// Joins a list of names into one readable sentence, so the player sees "a, b and c" instead of
// "a, b, c". Pure rule: it never touches the world.
namespace ListText
{
	// The items joined with ", " and the last one with " and ". No items gives an empty string.
	CHILLFARMGAME_API FString Join(const TArray<FString>& InItems);
}
