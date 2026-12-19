#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "TileGrid.h"
#include "TileTerrain.h"


// Everything the mesh of one chunk is made of, copied on the game thread. It holds only the tiles around
// the chunk, so it is small, and it shares nothing with the map: the mesh can be built on any thread
// while tiles change, and thrown away when it is no longer wanted.
struct FTileChunkMeshInput
{
	FTileGrid Tiles;
	FTileTerrainShape Shape;
	FTileTerrainPalette Palette;

	// The chunk is the tiles in [First, End).
	FIntPoint First = FIntPoint::ZeroValue;
	FIntPoint End = FIntPoint::ZeroValue;
	float WaterBankMaxDistance = 4.f;
};


// The finished sections, as a procedural mesh component stores them.
struct FTileChunkMesh
{
	FProcMeshSection Ground;
	FProcMeshSection Water;
};


namespace TileChunkMesh
{
	// Game thread only: reads the live grid.
	CHILLFARMGAME_API FTileChunkMeshInput MakeInput(const FTileGrid& InGrid, const FTileTerrainShape& InShape,
		const FTileTerrainPalette& InPalette, const FIntPoint& InFirst, const FIntPoint& InEnd, float InWaterBankMaxDistance);

	// Any thread. The same mesh TileTerrain::BuildChunk gives on the whole grid.
	CHILLFARMGAME_API FTileChunkMesh Build(const FTileChunkMeshInput& InInput);

	// True when at most colours, normals and UVs differ, so collision and navigation made from one fit the other.
	CHILLFARMGAME_API bool HasSameShape(const FProcMeshSection& InA, const FProcMeshSection& InB);
}
