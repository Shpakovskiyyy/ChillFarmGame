#pragma once

#include "CoreMinimal.h"

// What happened to an animal last night, as seen by the caretaker. Happiness is 0..100.
struct FAnimalNight
{
	bool bFed = false;
	bool bPetted = false;
	bool bInRain = false;
};

// How care changes an animal's happiness. A pure rule: no world, no subsystem, no saving.
// The eggs are AnimalProduce's.
namespace AnimalCare
{
	// Happiness after a night: fed +5, not fed -15, petted +3, in rain -5. All are added, then
	// the result is clamped to 0..100.
	CHILLFARMGAME_API int32 AfterNight(int32 InHappiness, const FAnimalNight& InNight);
}
