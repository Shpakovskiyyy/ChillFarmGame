#include "FarTerrain.h"

#include "TileChunkVisualData.h"
#include "TileGrid.h"
#include "TileTerrain.h"

#include "Async/ParallelFor.h"
#include "ProceduralMeshComponent.h"


namespace FarTerrain
{
	// TileTerrain emits (S+1)^2 vertices per tile before the map skirts. Use the actual
	// rendered sample, including wobble, ramps and colour, even at a diagonal neighbour.
	const FProcMeshVertex* FindBorder(const TMap<FIntPoint, FTileChunkVisualData>& Near,
		const FIntPoint& Size, int32 ChunkSize, int32 S, const FIntPoint& Sample)
	{
		const int32 Span = ChunkSize * S;
		const auto Last = FIntPoint(Sample.X / Span, Sample.Y / Span);
		const auto First = Last - FIntPoint(Sample.X % Span == 0, Sample.Y % Span == 0);
		for (int32 Y = First.Y; Y <= Last.Y; ++Y)
		{
			for (int32 X = First.X; X <= Last.X; ++X)
			{
				const auto Chunk = FIntPoint(X, Y);
				const auto* Data = Near.Find(Chunk);
				if (!Data || !Data->Terrain) continue;
				const auto* Section = Data->Terrain->GetProcMeshSection(0);
				if (!Section) continue;
				const auto Local = Sample - Chunk * Span;
				const auto Extent = (Size - Chunk * ChunkSize).ComponentMin(FIntPoint(ChunkSize, ChunkSize));
				const auto Tile = FIntPoint(FMath::Min(Local.X / S, Extent.X - 1),
					FMath::Min(Local.Y / S, Extent.Y - 1));
				const auto Offset = Local - Tile * S;
				const int32 Base = (Tile.X + Tile.Y * Extent.X) * (S + 1) * (S + 1);
				const int32 Index = Base + Offset.X + Offset.Y * (S + 1);
				if (Section->ProcVertexBuffer.IsValidIndex(Index)) return &Section->ProcVertexBuffer[Index];
			}
		}
		return nullptr;
	}

	FProcMeshVertex SampleGround(const FTileGrid& Grid, const FTileTerrainShape& Shape,
		const TileTerrain::FGroundPaint& Paint, const FIntPoint& Point, int32 Step,
		int32 Index, TMultiMap<FIntPoint, int32>& Banks)
	{
		const auto& Layout = Grid.GetLayout();
		const auto Last = Layout.Size - FIntPoint(1, 1);
		const auto At = [&](int32 X, int32 Y) -> const FTileData&
		{
			return Grid.GetTile(FIntPoint(FMath::Clamp(X, 0, Last.X), FMath::Clamp(Y, 0, Last.Y)));
		};
		const auto LevelAt = [&](int32 X, int32 Y)
		{
			const auto& Tile = At(X, Y);
			return Tile.Height + (Tile.IsWater() ? -Shape.WaterBedDepth : Tile.IsSlope() ? 0.5f : 0.f);
		};
		const int32 X = Point.X, Y = Point.Y;
		const auto A = LevelAt(X, Y), B = LevelAt(X - 1, Y);
		const auto C = LevelAt(X, Y - 1), D = LevelAt(X - 1, Y - 1);
		const auto Level = 0.25f * (A + B + C + D);
		const auto Run = 2.0 * Step * Layout.TileSize / Layout.LevelHeight;
		FProcMeshVertex Vertex;
		Vertex.Position = Layout.Origin + FVector(X * Layout.TileSize, Y * Layout.TileSize, Level * Layout.LevelHeight);
		Vertex.Normal = FVector(LevelAt(X - Step, Y) - LevelAt(X + Step, Y),
			LevelAt(X, Y - Step) - LevelAt(X, Y + Step), Run).GetSafeNormal();
		Vertex.UV0 = FVector2D(X, Y);

		// Keep the coarse position and lighting. At a bank or a snow edge the eight-tile
		// gradient can paint grass over a cliff, so use the detailed slope for colour alone.
		if (A != B || A != C || A != D || At(X, Y).IsSlope())
		{
			Banks.Add(Point, Index);
			return Vertex;
		}
		auto Normal = FVector::UpVector;
		Vertex.Color = Paint.Sample(Grid, Vertex.UV0, Level, Normal).ToFColor(false);
		return Vertex;
	}

	// Reuse the ground triangulation for water, including the fine samples along a streamed bank.
	// The near sheet can run under the shore even when the last wet tile is on the other side.
	void AddWater(const FTileGrid& Grid, const FTileTerrainShape& Shape, const FIntPoint& Min,
		const FIntPoint& Max, const bool* Split, const FProcMeshSection& Ground, int32 Start,
		TArray<int32>& WaterIndices, FProcMeshSection& Water)
	{
		const auto& Layout = Grid.GetLayout();
		const auto First = Min - FIntPoint(Split[0], Split[3]);
		const auto End = Max + FIntPoint(Split[2], Split[1]);
		int32 Level = INDEX_NONE;
		for (int32 Y = First.Y; Y < End.Y && Level == INDEX_NONE; ++Y)
		{
			for (int32 X = First.X; X < End.X; ++X)
			{
				const auto& Tile = Grid.GetTile(FIntPoint(X, Y));
				if (!Tile.IsWater()) continue;
				Level = Tile.Height;
				break;
			}
		}
		if (Level == INDEX_NONE) return;

		// Store the index plus one so zero means this vertex has no water copy yet.
		WaterIndices.SetNumZeroed(Ground.ProcVertexBuffer.Num());
		for (int32 J = Start; J < Ground.ProcIndexBuffer.Num(); ++J)
		{
			const int32 Index = Ground.ProcIndexBuffer[J];
			auto& Slot = WaterIndices[Index];
			if (!Slot)
			{
				auto Vertex = Ground.ProcVertexBuffer[Index];
				const auto Near = TileTerrain::WaterLevelAt(Grid, Vertex.UV0);
				const auto GroundLevel = (Vertex.Position.Z - Layout.Origin.Z) / Layout.LevelHeight;
				double Depth = 0.0;
				double Surface;
				if (Near)
				{
					Surface = TileTerrain::WaterSurfaceAt(Grid, Shape, Vertex.UV0, *Near, GroundLevel, Depth);
				}
				else
				{
					// No water by this vertex: it only ends the cell's sheet, so it stays under lower ground
					// and does not spread water over a slope eight tiles wide.
					constexpr double DryVertexSinkLevels = 0.1;
					Surface = FMath::Min(Level - static_cast<double>(Shape.WaterSurfaceDrop), GroundLevel - DryVertexSinkLevels);
					Depth = Surface - GroundLevel;
				}
				const auto Z = Layout.Origin.Z + Surface * Layout.LevelHeight;
				Vertex.UV1 = FVector2D(Depth, 1.0);
				Vertex.Position.Z = Z;
				Vertex.Normal = FVector::UpVector;
				Vertex.Color = FColor::White;
				Slot = Water.ProcVertexBuffer.Add(Vertex) + 1;
				Water.SectionLocalBox += Vertex.Position;
			}
			Water.ProcIndexBuffer.Add(Slot - 1);
		}
	}

	void BuildPatch(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette,
		const TMap<FIntPoint, FTileChunkVisualData>& InNear, int32 InChunkSize, const FIntPoint& InPatch,
		FProcMeshSection& OutGround, FProcMeshSection& OutWater)
	{
		const auto& Layout = InGrid.GetLayout();
		const auto Size = Layout.Size;
		const auto Paint = TileTerrain::FGroundPaint(InShape, InPalette);
		// About 256 samples across the map at either game size.
		constexpr int32 CoarseSamplingThresholdTiles = 1024;
		constexpr int32 CoarseSampleStepTiles = 8;
		constexpr int32 FineSampleStepTiles = 4;
		const int32 Step = Size.GetMax() > CoarseSamplingThresholdTiles ? CoarseSampleStepTiles : FineSampleStepTiles;
		const int32 S = FMath::Clamp(InShape.Subdivisions, 1, TileTerrain::MaxTerrainSubdivisions);
		auto& Vertices = OutGround.ProcVertexBuffer;
		auto& Indices = OutGround.ProcIndexBuffer;
		TArray<int32> WaterIndices;
		TMultiMap<FIntPoint, int32> Banks;
		const int32 Side = FMath::DivideAndRoundUp(InChunkSize, Step);
		const int32 Count = ChunksPerPatch * ChunksPerPatch;
		Vertices.Reserve(Count * (Side + 1) * (Side + 1));
		Indices.Reserve(Count * Side * Side * TileTerrain::IndicesPerTerrainQuad);

		for (int32 I = 0; I < Count; ++I)
		{
			const auto Chunk = InPatch * ChunksPerPatch + FIntPoint(I % ChunksPerPatch, I / ChunksPerPatch);
			const auto First = Chunk * InChunkSize;
			if (!Layout.Contains(First) || InNear.Contains(Chunk)) continue;
			const auto End = (First + FIntPoint(InChunkSize, InChunkSize)).ComponentMin(Size);
			const int32 NX = FMath::DivideAndRoundUp(End.X - First.X, Step);
			const int32 NY = FMath::DivideAndRoundUp(End.Y - First.Y, Step);
			const uint32 Base = Vertices.Num();
			for (int32 Y = 0; Y <= NY; ++Y)
			{
				for (int32 X = 0; X <= NX; ++X)
				{
					const auto Point = (First + FIntPoint(X, Y) * Step).ComponentMin(End);
					const auto* Border = X == 0 || Y == 0 || X == NX || Y == NY
						? FindBorder(InNear, Size, InChunkSize, S, Point * S) : nullptr;
					Vertices.Add(Border ? *Border : SampleGround(InGrid, InShape, Paint, Point, Step,
						Vertices.Num(), Banks));
				}
			}

			const auto West = InNear.Contains(Chunk - FIntPoint(1, 0));
			const auto South = InNear.Contains(Chunk + FIntPoint(0, 1));
			const auto East = InNear.Contains(Chunk + FIntPoint(1, 0));
			const auto North = InNear.Contains(Chunk - FIntPoint(0, 1));
			for (int32 Y = 0; Y < NY; ++Y)
			{
				for (int32 X = 0; X < NX; ++X)
				{
					const uint32 A = Base + Y * (NX + 1) + X;
					const uint32 B = A + NX + 1;
					const bool Split[] = { West && !X, South && Y + 1 == NY, East && X + 1 == NX, North && !Y };
					const auto Min = First + FIntPoint(X, Y) * Step;
					const auto Max = (Min + FIntPoint(Step, Step)).ComponentMin(End);
					const int32 Start = Indices.Num();
					if (!Split[0] && !Split[1] && !Split[2] && !Split[3])
					{
						Indices.Append({ A, B, A + 1, A + 1, B, B + 1 });
					}
					else
					{
						// A fan handles two detailed edges meeting at a corner without T-junctions.
						const uint32 Corners[] = { A, B, B + 1, A + 1, A };
						const FIntPoint Points[] = { Min, { Min.X, Max.Y }, Max, { Max.X, Min.Y }, Min };
						auto Centre = SampleGround(InGrid, InShape, Paint, (Min + Max) / 2, Step,
							Vertices.Num(), Banks);
						Centre.UV0 = (Vertices[A].UV0 + Vertices[B + 1].UV0) * 0.5;
						Centre.Position.X = Layout.Origin.X + Centre.UV0.X * Layout.TileSize;
						Centre.Position.Y = Layout.Origin.Y + Centre.UV0.Y * Layout.TileSize;
						const uint32 Middle = Vertices.Add(Centre);
						constexpr int32 QuadEdgeCount = UE_ARRAY_COUNT(Split);
						for (int32 Edge = 0; Edge < QuadEdgeCount; ++Edge)
						{
							uint32 Previous = Corners[Edge];
							if (Split[Edge])
							{
								const auto Delta = Points[Edge + 1] - Points[Edge];
								const int32 Length = FMath::Abs(Delta.X) + FMath::Abs(Delta.Y);
								for (int32 J = 1; J < Length * S; ++J)
								{
									const auto Sample = Points[Edge] * S + (Delta / Length) * J;
									const auto* Border = FindBorder(InNear, Size, InChunkSize, S, Sample);
									if (!Border) continue;
									const uint32 Next = Vertices.Add(*Border);
									Indices.Append({ Middle, Previous, Next });
									Previous = Next;
								}
							}
							Indices.Append({ Middle, Previous, Corners[Edge + 1] });
						}
					}

					AddWater(InGrid, InShape, Min, Max, Split, OutGround, Start, WaterIndices, OutWater);
				}
			}
		}
		// Up to four chunks share a corner. Blur its neighbourhood just once, then paint
		// all copies in the same worker. Stitched vertices already have their exact colour.
		TArray<FIntPoint> Points;
		Banks.GetKeys(Points);
		constexpr int32 MinSamplesPerBatch = 4;
		const auto Scale = Layout.LevelHeight / (2.0 * (Layout.TileSize / S));
		ParallelFor(TEXT("FarTerrainBanks"), Points.Num(), MinSamplesPerBatch, [&](int32 I)
		{
			const auto Point = Points[I];
			const auto Centre = Point * S;
			const auto Radius = FIntPoint(1, 1);
			TArray<double> Levels;
			TileTerrain::ComputeLevels(InGrid, InShape, Centre - Radius, Centre + Radius, Levels);
			auto Normal = FVector((Levels[3] - Levels[5]) * Scale, (Levels[1] - Levels[7]) * Scale, 1.0);
			Normal.Normalize();
			const auto Color = Paint.Sample(InGrid, FVector2D(Point), Levels[4], Normal).ToFColor(false);
			for (auto It = Banks.CreateConstKeyIterator(Point); It; ++It) Vertices[It.Value()].Color = Color;
		});
		for (const auto& Vertex : Vertices) OutGround.SectionLocalBox += Vertex.Position;
	}
}
