#pragma once

#include "CoreMinimal.h"

// What happened to an animal last night, as seen by the caretaker. Happiness is 0..100.
struct FAnimalNight
{
	bool bFed = false;
	bool bPetted = false;
	bool bInRain = false;
};

// How care changes an animal's happiness and how many eggs a happy animal lays. Pure rules: no world,
// no subsystem, no saving.
namespace AnimalCare
{
	// Happiness after a night: fed +5, not fed -15, petted +3, in rain -5. All are added, then
	// the result is clamped to 0..100.
	CHILLFARMGAME_API int32 AfterNight(int32 InHappiness, const FAnimalNight& InNight);

	// Eggs laid today: none when the animal is not fed, 2 when fed and happiness is 80 or more,
	// 1 otherwise.
	CHILLFARMGAME_API int32 GetEggs(int32 InHappiness, bool bInFed);
}
