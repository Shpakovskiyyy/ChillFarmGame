#pragma once

#include "CoreMinimal.h"


// The noise generation is built on.
namespace TileNoise
{
	// Gives what FMath::PerlinNoise2D gives in the editor, bit for bit, in every build. The engine's own is compiled
	// into its Core, which rounds differently in the packaged game, so the same seed gave slightly different land
	// there (D106). Anything that decides what a map looks like has to use this one.
	CHILLFARMGAME_API float Perlin2D(const FVector2D& InPoint);
}
