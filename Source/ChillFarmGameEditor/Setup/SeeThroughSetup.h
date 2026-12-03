#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialParameterCollection;

// The see-through mask (D39) that -run=SeeThroughSetup puts into M_ToonProp and -run=TerrainSetup into
// M_Terrain: pixels in a cone from the camera to the farmer (or the cursor) are dithered away. The HLSL
// and its C++ twin live in OcclusionRules.
namespace SeeThroughSetup
{
	// Pixels lower than this above the farmer's feet never fade, per material (cm). Props: grass and
	// crops at the feet stay. Terrain: the ground being walked on and the next step down stay.
	inline constexpr float PropMinRise = 40.f;
	inline constexpr float TerrainMinRise = 60.f;

	// Adds the SeeThrough* vectors MPC_World lacks and keeps Reserved last. True when it changed.
	bool AddParameters(UMaterialParameterCollection& InWorld);

	// Builds the mask (or updates its code when it is there already): a Custom node into the opacity mask,
	// multiplied with any mask the material had, the material made Masked, and shadows cast as before
	// (Shadow Pass Switch). True when the material changed.
	bool SetUpMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, float InMinRise);
}
