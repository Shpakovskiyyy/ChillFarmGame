#pragma once

#include "CoreMinimal.h"


namespace TileGeneration
{
	// Version of the code that turns a seed into a map. Add one when a change to the passes gives an
	// existing seed another map. Saves carry it, so a log or a refused load can say which generator made
	// a farm, and a save from a newer generator is not squeezed onto an older map.
	//
	// Whether a save fits the map exactly is decided by the map's hash, not by this number, so changed
	// settings or data assets and a forgotten bump are noticed too.
	//
	// 0: saves made before the version existed.
	// 1: one pipeline with optional regions and mixed water sizes (D42).
	// 2: big lakes with varied outlines and graded banks.
	// 3: roads to the villages.
	// 4: the packaged game makes the same map as the editor (D106). Maps made in the editor did not change.
	// 5: wide rivers without dry teeth in their banks.
	// 6: every world has regions (D86).
	// 7: a town near the farm (D136).
	inline constexpr int32 WorldVersion = 7;

	// Farms saved by an older generator have their home where the level puts it, not in a farm region.
	inline constexpr int32 RegionalFarmVersion = 6;
}
