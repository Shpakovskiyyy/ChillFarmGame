#pragma once

#include "CoreMinimal.h"

class UPackage;

// Bakes crown-pad centres and radii and a wood marker into static mesh UVs for M_ToonProp.
namespace TreePadSetup
{
	inline constexpr int32 CenterXYChannel = 2;
	inline constexpr int32 CenterZRadiusChannel = 3;

	// UV3 carries centre Z plus a marker, and the negative of radius plus a marker.
	// A signed record with a zero centre and radius marks wood. Ordinary UVs,
	// including the last UV returned for a missing channel, must not look like either record.
	inline constexpr int32 CenterZMarker = 8192;
	inline constexpr int32 CenterZLimit = 2048;
	inline constexpr int32 RadiusMarker = 4096;
	inline constexpr int32 RadiusLimit = 512;

	// Finds the tree meshes, bakes changed source data and rebuilds their generated LODs.
	// Adds verified changed packages to OutPackages. False on a load, bake or validation error.
	bool BakeTrees(TArray<UPackage*>& OutPackages);
}
