#pragma once

#include "NativeGameplayTags.h"

// The farmer's gameplay tags. Declared in C++, so a misspelt one does not compile.
namespace FarmerTags
{
	// The farmer stayed up until the clock ran out (UFarmerEffect_Tired).
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Tired);

	// Names of the farm actions. An effect can block one, or Ability.Farm for all of them.
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Till);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Water);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Plant);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Harvest);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Refill);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_ClearWeeds);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Chop);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Mine);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Fish);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Fertilize);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_DigUp);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_Pick);
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Farm_ClearPests);

	// How much energy UFarmerEnergyEffect adds (negative: takes).
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Energy);

	// What UFarmerSpeedEffect multiplies the walking speed by.
	CHILLFARMGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_MoveSpeed);
}
