#pragma once

#include "CoreMinimal.h"

// The moon phase name for one night. The phase is a plain function of the day, like the weather,
// so nothing is saved and a load gives the same name.
namespace MoonPhaseNames
{
	enum class EMoonPhaseName : uint8 { New, WaxingCrescent, FirstQuarter, WaxingGibbous, Full, WaningGibbous, LastQuarter, WaningCrescent };

	// The name of the phase: the input is wrapped into 0..1 (0 is new, 0.5 is full), so phases
	// outside the cycle and negative phases wrap onto it.
	CHILLFARMGAME_API EMoonPhaseName Get(float InPhase01);

	// As the player reads it, inside a sentence: "waxing crescent".
	CHILLFARMGAME_API FText GetText(EMoonPhaseName InPhase);
}
