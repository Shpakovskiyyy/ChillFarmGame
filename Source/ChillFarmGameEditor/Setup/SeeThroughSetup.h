#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialParameterCollection;

// Sets up the opening around the farmer in the terrain and tree materials, with its leaf rim.
// OcclusionRules holds the rule twins.
namespace SeeThroughSetup
{
	// Adds the SeeThrough* vectors MPC_World lacks and keeps Reserved last. True when it changed.
	bool AddParameters(UMaterialParameterCollection& InWorld);

	// Builds the opening's mask for M_Terrain. True when the material changed.
	bool SetUpTerrainMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld);

	// Cuts the opening through baked crowns and wood, with a leaf rim on the crowns,
	// preserving the original mask and shadows. Upgrades existing nodes in place.
	// True when the material changed.
	bool SetUpTreeMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld);
}
