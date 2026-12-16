#pragma once

#include "CoreMinimal.h"

// A campfire's fuel, in minutes of burn time. Each wood adds a fixed amount of fuel up to a cap;
// the fire is lit while any fuel remains. A pure value: nothing here touches the world.
struct CHILLFARMGAME_API FCampfire
{
	int32 Fuel = 0;

	// Adds up to InWood wood, each giving MinutesPerWood fuel, never passing MaxFuel.
	// Returns how many wood were actually used. Wood of 0 or less uses nothing.
	int32 AddWood(int32 InWood);

	// Burns off InMinutes of fuel, never below 0. Minutes of 0 or less do nothing.
	void Tick(int32 InMinutes);

	bool IsLit() const { return Fuel > 0; }
};
