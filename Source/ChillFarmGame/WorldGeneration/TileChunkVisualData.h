#pragma once

#include "TileVisualKey.h"
#include "TileChunkVisualData.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UProceduralMeshComponent;

USTRUCT()
struct FTileChunkVisualData
{
	GENERATED_BODY()
	
	FIntPoint ChunkCoordinate;

	UPROPERTY()
	TMap<FTileVisualKey, UHierarchicalInstancedStaticMeshComponent*> Meshes;

	// Invisible boxes over water that only characters collide with, so water cannot be walked on.
	UPROPERTY()
	UHierarchicalInstancedStaticMeshComponent* WaterBlockers = nullptr;

	// The sides between elevation levels, see TileCliffs.
	UPROPERTY()
	UHierarchicalInstancedStaticMeshComponent* Cliffs = nullptr;

	// Slope pieces, one component per piece shape and tile type (and watered state), for the shapes
	// the visual set has a mesh for.
	UPROPERTY()
	TArray<UHierarchicalInstancedStaticMeshComponent*> Slopes;

	// The smooth ground of the chunk (TileTerrain), when the terrain settings draw it instead of the
	// tile, slope and cliff pieces. Water is still drawn by its own instances above it.
	UPROPERTY()
	UProceduralMeshComponent* Terrain = nullptr;
};