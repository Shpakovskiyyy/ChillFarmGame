#pragma once

#include "CoreMinimal.h"

// How a temperature is written as text. Pure rules: the same number always gives the same string,
// so nothing here touches the world and nothing is saved.
namespace TemperatureText
{
	// The whole-degree text with a space and a capital C, for example "12 C". Rounds to the nearest
	// degree and never writes "-0": -0.4 reads as "0 C".
	CHILLFARMGAME_API FString Format(float InCelsius);
}
