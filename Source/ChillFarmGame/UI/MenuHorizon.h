#pragma once

#include "CoreMinimal.h"

class FTileGrid;
struct FProcMeshSection;
struct FTileTerrainPalette;
struct FTileTerrainShape;


// The land behind the menu's farm: what the save's piece of the map leaves out, up to the horizon.
//
// A coarse sheet a little under the saved land that shows only where the detailed ground ends. Past the saved
// piece, and past the map's own edge, whatever is at the border goes on: meadow stays meadow and sea stays sea.
namespace MenuHorizon
{
	// InFirst and InEnd are the saved tiles, [first, end). Of those, nothing is made within InHoleRadius of InFocus,
	// where the detailed ground is drawn.
	CHILLFARMGAME_API void Build(const FTileGrid& InGrid, const FIntPoint& InFirst, const FIntPoint& InEnd, const FTileTerrainShape& InShape,
		const FTileTerrainPalette& InPalette, const FVector2D& InFocus, double InHoleRadius, FProcMeshSection& OutGround, FProcMeshSection& OutWater);
}
