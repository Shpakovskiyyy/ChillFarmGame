#pragma once

#include "CoreMinimal.h"

class FTileGrid;
struct FProcMeshSection;
struct FTileChunkVisualData;
struct FTileTerrainPalette;
struct FTileTerrainShape;


// Distant ground is visual only. One patch batches several streaming chunks and omits the ones
// already drawn in detail. Along their borders it shares every vertex of the smooth ground.
namespace FarTerrain
{
	inline constexpr int32 ChunksPerPatch = 4;

	void BuildPatch(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette,
		const TMap<FIntPoint, FTileChunkVisualData>& InNear, int32 InChunkSize, const FIntPoint& InPatch,
		FProcMeshSection& OutGround, FProcMeshSection& OutWater);
}
