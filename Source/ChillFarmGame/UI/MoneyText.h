#pragma once

#include "CoreMinimal.h"

// How a money amount reads on screen: digits grouped in threes with commas, without a unit: the
// journal draws a coin beside it. A minus sign goes first. The text is the same in every culture, so it does not go through
// FText::AsNumber.
namespace MoneyText
{
	CHILLFARMGAME_API FString Format(int32 InAmount);
}
