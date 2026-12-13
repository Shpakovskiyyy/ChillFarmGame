#pragma once

#include "CoreMinimal.h"

// How much sunlight a crop tile gets when tall crops stand next to it. A pure rule: it takes the
// set of tall tiles and returns a number, and never touches the world.
namespace CropShade
{
	// The share of sunlight one tall neighbouring tile takes away.
	inline constexpr float ShadePerNeighbour = 0.2f;

	// The least sunlight a crop tile ever gets, however many tall neighbours it has.
	inline constexpr float MinSunlight = 0.4f;

	// The sunlight a crop on InTile gets: 1.0 with no tall neighbours, minus ShadePerNeighbour for
	// each of the 8 surrounding tiles that is tall, never below MinSunlight. A tall crop is never
	// shaded and gets 1.0. The tile itself being tall is not its own neighbour.
	CHILLFARMGAME_API float GetSunlight(const FIntPoint& InTile, const TSet<FIntPoint>& InTallTiles, bool bInSelfTall);
}
