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
	// Upper bound for an animal's happiness.
	inline constexpr int32 MaxHappiness = 100;

	// Happiness gained for a night the animal was fed.
	inline constexpr int32 FedHappinessGain = 5;

	// Happiness lost for a night the animal went unfed.
	inline constexpr int32 NotFedHappinessLoss = 15;

	// Happiness gained for a night the animal was petted.
	inline constexpr int32 PettedHappinessGain = 3;

	// Happiness lost when the animal stayed out in the rain.
	inline constexpr int32 RainHappinessLoss = 5;

	// Happiness at which a fed animal lays TwoEggLayCount eggs instead of one.
	inline constexpr int32 TwoEggHappiness = 80;

	// Eggs a very happy fed animal lays in a day.
	inline constexpr int32 TwoEggLayCount = 2;

	// Happiness after a night: FedHappinessGain when fed, NotFedHappinessLoss when not fed,
	// PettedHappinessGain when petted, RainHappinessLoss in the rain. All are added, then
	// the result is clamped to 0..100.
	CHILLFARMGAME_API int32 AfterNight(int32 InHappiness, const FAnimalNight& InNight);

	// Eggs laid today: none when the animal is not fed, TwoEggLayCount when fed and happiness is
	// TwoEggHappiness or more, one otherwise.
	CHILLFARMGAME_API int32 GetEggs(int32 InHappiness, bool bInFed);
}
