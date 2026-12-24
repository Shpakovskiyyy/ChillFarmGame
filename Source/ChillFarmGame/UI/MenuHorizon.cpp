#include "MenuHorizon.h"

#include "TileGrid.h"
#include "TileTerrain.h"

#include "ProceduralMeshComponent.h"


namespace MenuHorizonPrivate
{
	constexpr int32 StepTiles = 4;

	// Beyond the saved piece, in tiles from its border. The last one is where the ground meets the sky.
	constexpr int32 OuterSteps[] = { 8, 32, 128, 512, 2000 };

	// Kept under the detailed ground, in levels, so it never shows through.
	constexpr double SinkLevels = 0.15;

	// The lines of the sheet along one axis, as tile corners.
	TArray<int32> MakeLines(int32 InFirst, int32 InEnd)
	{
		TArray<int32> Lines;
		for (int32 Index = UE_ARRAY_COUNT(OuterSteps) - 1; Index >= 0; --Index) Lines.Add(InFirst - OuterSteps[Index]);
		for (auto Line = InFirst; Line < InEnd; Line += StepTiles) Lines.Add(Line);
		Lines.Add(InEnd);
		for (const auto Step : OuterSteps) Lines.Add(InEnd + Step);
		return Lines;
	}
}


void MenuHorizon::Build(const FTileGrid& InGrid, const FIntPoint& InFirst, const FIntPoint& InEnd, const FTileTerrainShape& InShape,
	const FTileTerrainPalette& InPalette, const FVector2D& InFocus, double InHoleRadius, FProcMeshSection& OutGround, FProcMeshSection& OutWater)
{
	using namespace MenuHorizonPrivate;
	const auto& Layout = InGrid.GetLayout();
	const auto Last = InEnd - FIntPoint(1, 1);
	const auto At = [&](const FIntPoint& InTile) -> const FTileData&
	{
		return InGrid.GetTile(FIntPoint(FMath::Clamp(InTile.X, InFirst.X, Last.X), FMath::Clamp(InTile.Y, InFirst.Y, Last.Y)));
	};
	const auto WaterZ = [&](int32 InLevel) { return Layout.Origin.Z + (InLevel - InShape.WaterSurfaceDrop) * Layout.LevelHeight; };

	const auto LinesX = MakeLines(InFirst.X, InEnd.X);
	const auto LinesY = MakeLines(InFirst.Y, InEnd.Y);
	const auto ToWorld = [&Layout](int32 InX, int32 InY) { return FVector2D(Layout.Origin) + FVector2D(InX, InY) * Layout.TileSize; };

	auto& Vertices = OutGround.ProcVertexBuffer;
	for (const auto Y : LinesY)
	{
		for (const auto X : LinesX)
		{
			// The lowest ground its cells touch, so the sheet stays under all of it.
			auto Level = TNumericLimits<double>::Max();
			for (auto TileY = Y - StepTiles; TileY < Y + StepTiles; ++TileY)
			{
				for (auto TileX = X - StepTiles; TileX < X + StepTiles; ++TileX)
				{
					const auto& Near = At(FIntPoint(TileX, TileY));
					Level = FMath::Min(Level, Near.Height - (Near.IsWater() ? InShape.WaterBedDepth : 0.0));
				}
			}

			const auto& Tile = At(FIntPoint(X, Y));
			auto& Vertex = Vertices.AddDefaulted_GetRef();
			Vertex.Position = FVector(ToWorld(X, Y), Layout.Origin.Z + (Level - SinkLevels) * Layout.LevelHeight);
			Vertex.Normal = FVector::UpVector;
			Vertex.UV0 = FVector2D(X, Y);
			const auto Color = Tile.IsWater() ? InPalette.WaterBed : InPalette.Types[static_cast<int32>(Tile.Type)];
			Vertex.Color = Color.ToFColor(false);
			OutGround.SectionLocalBox += Vertex.Position;
		}
	}

	for (int32 Row = 0; Row + 1 < LinesY.Num(); ++Row)
	{
		for (int32 Column = 0; Column + 1 < LinesX.Num(); ++Column)
		{
			const auto Min = FIntPoint(LinesX[Column], LinesY[Row]);
			const auto Max = FIntPoint(LinesX[Column + 1], LinesY[Row + 1]);
			const auto Near = ToWorld(Min.X, Min.Y) - InFocus;
			const auto Far = ToWorld(Max.X, Max.Y) - InFocus;
			const auto Furthest = FVector2D(FMath::Max(FMath::Abs(Near.X), FMath::Abs(Far.X)), FMath::Max(FMath::Abs(Near.Y), FMath::Abs(Far.Y)));
			// Past the border there is no detailed ground, however near it is.
			const auto bSaved = Min.X >= InFirst.X && Min.Y >= InFirst.Y && Max.X <= InEnd.X && Max.Y <= InEnd.Y;
			if (bSaved && Furthest.Size() < InHoleRadius) continue;

			const uint32 A = Row * LinesX.Num() + Column;
			const uint32 B = A + LinesX.Num();
			OutGround.ProcIndexBuffer.Append({ A, B, A + 1, A + 1, B, B + 1 });

			TOptional<int32> Water;
			const auto End = Max.ComponentMin(Min + FIntPoint(StepTiles, StepTiles));
			for (auto Y = Min.Y; Y < End.Y && !Water; ++Y)
			{
				for (auto X = Min.X; X < End.X && !Water; ++X)
				{
					const auto& Tile = At(FIntPoint(X, Y));
					if (Tile.IsWater()) Water = Tile.Height;
				}
			}
			if (!Water) continue;

			const uint32 First = OutWater.ProcVertexBuffer.Num();
			for (const auto Corner : { A, B, A + 1, B + 1 })
			{
				auto Vertex = Vertices[Corner];
				const auto Z = WaterZ(*Water);
				// The depth under it in levels, as the water's material reads it.
				Vertex.UV1 = FVector2D((Z - Vertex.Position.Z) / Layout.LevelHeight, 1.0);
				Vertex.Position.Z = Z;
				Vertex.Color = FColor::White;
				OutWater.ProcVertexBuffer.Add(Vertex);
				OutWater.SectionLocalBox += Vertex.Position;
			}
			OutWater.ProcIndexBuffer.Append({ First, First + 1, First + 2, First + 2, First + 1, First + 3 });
		}
	}
}
