#pragma once

#include "CoreMinimal.h"

// Walking speed on paths. A pure rule: it reads the two booleans and returns a multiplier, it does
// not touch the world. UFarmerComponent::SetOnPath applies it; nothing gives boots yet.
namespace PathSpeed
{
	// Walking speed with neither a path nor boots.
	inline constexpr float BaseMultiplier = 1.0f;

	// What a path adds, and what boots add. They stack.
	inline constexpr float PathBonus = 0.25f;
	inline constexpr float BootsBonus = 0.15f;

	// The walking speed multiplier: base, plus the path bonus when on a path, plus the boot bonus.
	CHILLFARMGAME_API float Multiplier(bool bOnPath, bool bBoots);
}
