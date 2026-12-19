#include "TileChunkMesh.h"


namespace TileChunkMeshPrivate
{
	void Convert(const FTileTerrainMesh& InMesh, FProcMeshSection& OutSection)
	{
		const int32 Num = InMesh.Positions.Num();
		OutSection.ProcVertexBuffer.SetNum(Num);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			auto& Vertex = OutSection.ProcVertexBuffer[Index];
			Vertex.Position = InMesh.Positions[Index];
			Vertex.Normal = InMesh.Normals[Index];
			Vertex.Color = InMesh.Colors[Index].ToFColor(/*bSRGB*/ false);
			Vertex.UV0 = InMesh.UV0[Index];
			Vertex.UV1 = InMesh.UV1[Index];
		}

		OutSection.ProcIndexBuffer.Reserve(InMesh.Triangles.Num());
		for (const int32 Index : InMesh.Triangles) OutSection.ProcIndexBuffer.Add(static_cast<uint32>(Index));
		OutSection.SectionLocalBox = InMesh.Bounds;
	}
}

FTileChunkMeshInput TileChunkMesh::MakeInput(const FTileGrid& InGrid, const FTileTerrainShape& InShape,
	const FTileTerrainPalette& InPalette, const FIntPoint& InFirst, const FIntPoint& InEnd, float InWaterBankMaxDistance)
{
	const int32 Margin = TileTerrain::GetChunkMargin(InShape, InWaterBankMaxDistance);
	FTileChunkMeshInput Input;
	Input.Tiles = InGrid.CopyWindow(InFirst - FIntPoint(Margin, Margin), InEnd + FIntPoint(Margin, Margin));
	Input.Shape = InShape;
	Input.Palette = InPalette;
	Input.First = InFirst;
	Input.End = InEnd;
	Input.WaterBankMaxDistance = InWaterBankMaxDistance;
	return Input;
}

FTileChunkMesh TileChunkMesh::Build(const FTileChunkMeshInput& InInput)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TileChunkMesh::Build);
	FTileTerrainMesh Ground, Water;
	TileTerrain::BuildChunk(InInput.Tiles, InInput.Shape, InInput.Palette, InInput.First, InInput.End, Ground, Water, InInput.WaterBankMaxDistance);

	FTileChunkMesh Mesh;
	TileChunkMeshPrivate::Convert(Ground, Mesh.Ground);
	TileChunkMeshPrivate::Convert(Water, Mesh.Water);

	// The ground collides. The water does not: the water blockers keep characters out, and clicks go
	// through it to the tile below.
	Mesh.Ground.bEnableCollision = true;
	return Mesh;
}

bool TileChunkMesh::HasSameShape(const FProcMeshSection& InA, const FProcMeshSection& InB)
{
	if (InA.ProcVertexBuffer.Num() != InB.ProcVertexBuffer.Num() || InA.ProcIndexBuffer != InB.ProcIndexBuffer) return false;
	for (int32 Index = 0; Index < InA.ProcVertexBuffer.Num(); ++Index)
	{
		if (InA.ProcVertexBuffer[Index].Position != InB.ProcVertexBuffer[Index].Position) return false;
	}
	return true;
}
