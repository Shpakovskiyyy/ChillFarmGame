#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialParameterCollection;

// Sets up the terrain and tree wood cones and the crown-pad mask with its leaf garland.
// OcclusionRules holds the rule twins.
namespace SeeThroughSetup
{
	// Adds the SeeThrough* vectors MPC_World lacks and keeps Reserved last. True when it changed.
	bool AddParameters(UMaterialParameterCollection& InWorld);

	// Builds the D39 cone mask for M_Terrain. True when the material changed.
	bool SetUpTerrainMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld);

	// Fades baked wood and parts whole crown pads with a leaf garland around the farmer,
	// preserving the original mask and shadows. Upgrades existing nodes in place.
	// True when the material changed.
	bool SetUpTreeMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld);
}
