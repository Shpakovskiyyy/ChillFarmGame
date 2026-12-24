// Specs for the smooth terrain (TileTerrain, pure grid maths): tile centres keep their level, steps
// become banks, chunks meet without seams, GetSurfaceZ lies on the drawn triangles, land stays above
// the water beside it, and the colours follow the tile types and the steepness.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileTerrain.h"

using namespace TileTestUtils;

namespace TileTerrainSpecPrivate
{
	FTileTerrainShape MakeShape(float InWobble = 0.f)
	{
		FTileTerrainShape Shape;
		Shape.Subdivisions = 4;
		Shape.EdgeWobble = InWobble;
		return Shape;
	}

	FTileTerrainPalette MakePalette()
	{
		FTileTerrainPalette Palette;
		Palette.Types[static_cast<int32>(ETileType::Grass)] = FLinearColor::Green;
		Palette.Types[static_cast<int32>(ETileType::Dirt)] = FLinearColor(0.4f, 0.2f, 0.1f);
		Palette.Cliff = FLinearColor::Red;
		Palette.WaterBed = FLinearColor::Blue;
		return Palette;
	}

	// A 9 x 9 field of grass on level 2 with a 3 x 3 plateau on level 4 in the middle.
	FTileGrid MakePlateau()
	{
		auto Grid = MakeGrid({ TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"),
			TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG") });
		SetHeights(Grid, { TEXT("222222222"), TEXT("222222222"), TEXT("222222222"), TEXT("222444222"), TEXT("222444222"),
			TEXT("222444222"), TEXT("222222222"), TEXT("222222222"), TEXT("222222222") });
		return Grid;
	}

	// A 9 x 5 field of grass, level 3 in the west four columns and level 2 in the rest.
	FTileGrid MakeStep()
	{
		auto Grid = MakeGrid({ TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG"), TEXT("GGGGGGGGG") });
		SetHeights(Grid, { TEXT("333322222"), TEXT("333322222"), TEXT("333322222"), TEXT("333322222"), TEXT("333322222") });
		return Grid;
	}

	double CentreZ(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntPoint& InTile)
	{
		const FVector Centre = InGrid.GetLayout().TileCenter(InTile);
		return TileTerrain::GetSurfaceZ(InGrid, InShape, FVector2D(Centre.X, Centre.Y));
	}

	// The vertex of a chunk mesh at a world XY, or null.
	const FVector* FindVertex(const FTileTerrainMesh& InMesh, const FVector2D& InXY, int32* OutIndex = nullptr)
	{
		for (int32 Index = 0; Index < InMesh.Positions.Num(); ++Index)
		{
			if (!FVector2D(InMesh.Positions[Index]).Equals(InXY, 1e-6) || !(InMesh.Normals[Index].Z > 0.0)) continue;

			if (OutIndex) *OutIndex = Index;
			return &InMesh.Positions[Index];
		}
		return nullptr;
	}
}

using namespace TileTerrainSpecPrivate;


BEGIN_DEFINE_SPEC(FTileTerrainSpec, "ChillFarmGame.WorldGeneration.Terrain", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileTerrainSpec)

void FTileTerrainSpec::Define()
{
	Describe("Heights", [this]()
	{
		It("keeps every tile centre within a tenth of a level of its level", [this]()
		{
			const auto Grid = MakePlateau();
			const auto Shape = MakeShape(0.12f);
			const auto& Layout = Grid.GetLayout();
			for (int32 Y = 0; Y < 9; ++Y)
			{
				for (int32 X = 0; X < 9; ++X)
				{
					const auto Tile = FIntPoint(X, Y);
					const double Expected = Layout.LevelToZ(Grid.GetTile(Tile).Height);
					TestEqual(*FString::Printf(TEXT("Centre of (%d, %d)"), X, Y), CentreZ(Grid, Shape, Tile), Expected, 0.1 * Layout.LevelHeight);
				}
			}
		});

		It("turns a step into a bank that falls steadily from the high level to the low one", [this]()
		{
			const auto Grid = MakePlateau();
			const auto Shape = MakeShape();
			const auto& Layout = Grid.GetLayout();

			// Along row 4 from the plateau's middle (tile 4) out to the field (tile 7).
			const double Y = Layout.TileCenter(FIntPoint(4, 4)).Y;
			double Previous = TNumericLimits<double>::Max();
			for (auto X = 4.5; X <= 7.5; X += 0.05)
			{
				const double Z = TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(X * Layout.TileSize, Y));
				TestTrue(*FString::Printf(TEXT("Never rises going out (x %.2f)"), X), Z <= Previous + 1e-6);
				TestTrue(*FString::Printf(TEXT("Between the levels (x %.2f)"), X), Z >= Layout.LevelToZ(2) - 1e-6 && Z <= Layout.LevelToZ(4) + 1e-6);
				Previous = Z;
			}

			// The edge between tiles 5 and 6 is halfway down.
			const double Edge = TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(6.0 * Layout.TileSize, Y));
			TestEqual(TEXT("Halfway down at the tile edge"), Edge, Layout.LevelToZ(3), 0.05 * Layout.LevelHeight);
		});

		It("keeps the steps as walls without softness", [this]()
		{
			const auto Grid = MakePlateau();
			auto Shape = MakeShape();
			Shape.Softness = 0.f;
			const auto& Layout = Grid.GetLayout();
			const double Y = Layout.TileCenter(FIntPoint(4, 4)).Y;
			TestEqual(TEXT("A quarter tile inside the plateau"), TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(5.75 * Layout.TileSize, Y)), Layout.LevelToZ(4), 1e-6);
			TestEqual(TEXT("A quarter tile outside it"), TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(6.25 * Layout.TileSize, Y)), Layout.LevelToZ(2), 1e-6);
		});

		It("gives the same heights from a patch as point by point", [this]()
		{
			const auto Grid = MakePlateau();
			const auto& Layout = Grid.GetLayout();
			FTileTerrainShape Shape;
			for (const auto& Tiles : { FIntRect(0, 0, 9, 9), FIntRect(2, 3, 9, 5), FIntRect(6, 6, 7, 7) })
			{
				const TileTerrain::FSurfacePatch Patch(Grid, Shape, Tiles);
				TestFalse(TEXT("Not the tile past its end"), Patch.Contains(Tiles.Max));
				for (auto Y = Tiles.Min.Y + 0.03; Y < Tiles.Max.Y; Y += 0.31)
				{
					for (auto X = Tiles.Min.X + 0.03; X < Tiles.Max.X; X += 0.31)
					{
						const auto Point = FVector2D(Layout.Origin) + FVector2D(X, Y) * Layout.TileSize;
						TestEqual(*FString::Printf(TEXT("At %.2f, %.2f"), X, Y), Patch.GetZ(Point), TileTerrain::GetSurfaceZ(Grid, Shape, Point), 1e-6);
					}
				}
			}
		});

		It("follows a slope from its low corners to its high ones", [this]()
		{
			auto Grid = MakeGrid({ TEXT("GGGGG"), TEXT("GGGGG"), TEXT("GGGGG") });
			SetHeights(Grid, { TEXT("22233"), TEXT("22233"), TEXT("22233") });
			for (int32 Y = 0; Y < 3; ++Y) Grid.ApplyMutation(FIntPoint(2, Y), FTileMutation().SetSlope(TileData::MakeEdgeSlope(FIntPoint(1, 0))));

			const auto Shape = MakeShape();
			const auto& Layout = Grid.GetLayout();
			TestEqual(TEXT("Middle of the slope"), CentreZ(Grid, Shape, FIntPoint(2, 1)), Layout.LevelToZ(2) + 0.5 * Layout.LevelHeight, 0.02 * Layout.LevelHeight);
		});
	});

	Describe("Walking", [this]()
	{
		It("leaves a one-tile ramp up a bank wide enough to walk up", [this]()
		{
			// Level 3 in the north, level 2 in the south, and one ramp up the bank at (3, 3), like the ramps
			// the generator joins terraces with.
			auto Grid = MakeGrid({ TEXT("GGGGGGG"), TEXT("GGGGGGG"), TEXT("GGGGGGG"), TEXT("GGGGGGG"), TEXT("GGGGGGG"), TEXT("GGGGGGG"), TEXT("GGGGGGG") });
			SetHeights(Grid, { TEXT("3333333"), TEXT("3333333"), TEXT("3333333"), TEXT("2222222"), TEXT("2222222"), TEXT("2222222"), TEXT("2222222") });
			Grid.ApplyMutation(FIntPoint(3, 3), FTileMutation().SetSlope(TileData::MakeEdgeSlope(FIntPoint(0, -1))));

			// Walkable: under 44 degrees with levels as high as tiles are wide, as in the game. The
			// navmesh agent is 0.68 tiles across; ask for a margin over that.
			const double MaxGradient = FMath::Tan(FMath::DegreesToRadians(44.0));
			constexpr double MinWidth = 0.9;
			for (const auto Wobble : { 0.f, 0.1f })
			{
				auto Shape = MakeShape(Wobble);
				Shape.Subdivisions = 8;
				const int32 S = Shape.Subdivisions;
				const auto Max = FIntPoint(7 * S, 7 * S);
				TArray<double> Levels;
				TileTerrain::ComputeLevels(Grid, Shape, FIntPoint(0, 0), Max, Levels);
				const int32 Stride = Max.X + 1;
				const auto Level = [&](int32 InX, int32 InY) { return Levels[InX + InY * Stride]; };
				const auto IsGentle = [&](int32 InX, int32 InY)
				{
					const double GX = (Level(InX + 1, InY) - Level(InX - 1, InY)) * S / 2.0;
					const double GY = (Level(InX, InY + 1) - Level(InX, InY - 1)) * S / 2.0;
					return FMath::Sqrt(GX * GX + GY * GY) < MaxGradient;
				};

				// Every row across the ramp, from the plateau down to the low ground: the gentle stretch
				// through the ramp's middle line.
				const int32 Middle = 3 * S + S / 2;
				double Narrowest = TNumericLimits<double>::Max();
				for (int32 Y = 2 * S + S / 2; Y <= 4 * S + S / 2; ++Y)
				{
					int32 Left = Middle, Right = Middle;
					if (!IsGentle(Middle, Y)) { Narrowest = 0.0; break; }
					while (Left > 1 && IsGentle(Left - 1, Y)) --Left;
					while (Right < Max.X - 1 && IsGentle(Right + 1, Y)) ++Right;
					Narrowest = FMath::Min(Narrowest, static_cast<double>(Right - Left) / S);
				}
				TestTrue(FString::Printf(TEXT("Wobble %.1f: narrowest walkable width %.2f tiles is at least %.2f"), Wobble, Narrowest, MinWidth), Narrowest >= MinWidth);
			}
		});
	});

	Describe("Water", [this]()
	{
		It("lays the bed below the water, puts the water over it and keeps the tops of the banks dry", [this]()
		{
			// Water on level 2 with banks on level 2 (flush) to the west and level 3 to the east.
			auto Grid = MakeGrid({ TEXT("GGWWWGG"), TEXT("GGWWWGG"), TEXT("GGWWWGG"), TEXT("GGWWWGG") });
			SetHeights(Grid, { TEXT("2222233"), TEXT("2222233"), TEXT("2222233"), TEXT("2222233") });

			const auto Shape = MakeShape(0.1f);
			const auto& Layout = Grid.GetLayout();
			const double WaterZ = Layout.LevelToZ(2) - Shape.WaterSurfaceDrop * Layout.LevelHeight;
			TestEqual(TEXT("Bed under the middle of the water"), CentreZ(Grid, Shape, FIntPoint(3, 1)), Layout.LevelToZ(2) - Shape.WaterBedDepth * Layout.LevelHeight, 0.1 * Layout.LevelHeight);

			for (int32 Y = 0; Y < 4; ++Y)
			{
				for (int32 X = 0; X < 7; ++X)
				{
					const auto bWater = Grid.GetTile(FIntPoint(X, Y)).IsWater();
					const double Z = CentreZ(Grid, Shape, FIntPoint(X, Y));
					TestTrue(*FString::Printf(TEXT("Centre of (%d, %d) is %s the water"), X, Y, bWater ? TEXT("under") : TEXT("above")), bWater ? Z < WaterZ : Z > WaterZ);
				}
			}

			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), Layout.Size, Ground, Water);
			TestTrue(TEXT("There is water"), Water.NumTriangles() > 0);
			for (const FVector& Vertex : Water.Positions)
			{
				if (FMath::IsNearlyEqual(Vertex.Z, WaterZ, 1e-6)) continue;

				AddError(FString::Printf(TEXT("Water vertex at (%.1f, %.1f) is not on the surface: %.2f"), Vertex.X, Vertex.Y, Vertex.Z));
				return;
			}

			// Every water tile's middle is covered: the sheet has a triangle around it.
			for (int32 X = 2; X <= 4; ++X)
			{
				const auto Middle = FVector2D(Layout.TileCenter(FIntPoint(X, 1)));
				const auto bCovered = Water.Positions.ContainsByPredicate([&Middle](const FVector& Vertex) { return FVector2D(Vertex).Equals(Middle, 1e-6); });
				TestTrue(*FString::Printf(TEXT("Water over the middle of tile (%d, 1)"), X), bCovered);
			}
			TestTrue(TEXT("The sheet covers the water out to its tiles' edges"), Water.Bounds.Min.X <= 2.0 * Layout.TileSize + 1e-6 && Water.Bounds.Max.X >= 5.0 * Layout.TileSize - 1e-6);
		});

		It("keeps a stream that steps down in one piece and still water flat", [this]()
		{
			// A stream one tile wide, level on 7 for three tiles, then down two levels and on down by one.
			auto Grid = MakeGrid({ TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG"), TEXT("WWWWWWWWWW"), TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG") });
			SetHeights(Grid, { TEXT("7775432222"), TEXT("7775432222"), TEXT("7775432222"), TEXT("7775432222"), TEXT("7775432222") });
			const auto Shape = MakeShape(0.1f);
			const auto& Layout = Grid.GetLayout();
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), Layout.Size, Ground, Water);

			const int32 Side = Shape.Subdivisions;
			const double Cell = Layout.TileSize / Side;
			TSet<FIntPoint> Covered;
			for (int32 I = 0; I + 2 < Water.Triangles.Num(); I += 3)
			{
				const FVector Middle = (Water.Positions[Water.Triangles[I]] + Water.Positions[Water.Triangles[I + 1]]
					+ Water.Positions[Water.Triangles[I + 2]]) / 3.0;
				Covered.Add(FIntPoint(FMath::FloorToInt32((Middle.X - Layout.Origin.X) / Cell),
					FMath::FloorToInt32((Middle.Y - Layout.Origin.Y) / Cell)));
			}
			int32 Missing = 0;
			for (int32 Y = 2 * Side; Y < 3 * Side; ++Y)
			{
				for (int32 X = 0; X < Layout.Size.X * Side; ++X) Missing += Covered.Contains(FIntPoint(X, Y)) ? 0 : 1;
			}
			TestEq(*this, TEXT("Cells of the stream without water"), Missing, 0);

			// The first two tiles are clear of every step: their surface is the flat sheet.
			const double FlatZ = Layout.LevelToZ(7) - Shape.WaterSurfaceDrop * Layout.LevelHeight;
			int32 Still = 0;
			for (const FVector& Vertex : Water.Positions)
			{
				if (Vertex.X > Layout.Origin.X + 1.5 * Layout.TileSize) continue;
				++Still;
				TestEqual(TEXT("Still water lies flat"), Vertex.Z, FlatZ, 1e-6);
			}
			TestTrue(TEXT("There is still water"), Still > 0);
		});

		It("covers a tall drop between high banks without lifting the sides of the stream", [this]()
		{
			// A stream two tiles wide, like the narrowest the generator lays, drops four levels; its banks stand
			// two above it.
			auto Grid = MakeGrid({ TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG"), TEXT("WWWWWWWWWW"), TEXT("WWWWWWWWWW"), TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG") });
			SetHeights(Grid, { TEXT("9995555555"), TEXT("9995555555"), TEXT("7773333333"), TEXT("7773333333"), TEXT("9995555555"), TEXT("9995555555") });
			const auto Shape = MakeShape();
			const auto& Layout = Grid.GetLayout();
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), Layout.Size, Ground, Water);

			const double Drop = Shape.WaterSurfaceDrop * Layout.LevelHeight;
			const double Middle = Layout.Origin.Y + 3.0 * Layout.TileSize;
			const double Step = Layout.Origin.X + 3.0 * Layout.TileSize;
			int32 OnMiddle = 0;
			for (const FVector& Vertex : Water.Positions)
			{
				if (FMath::IsNearlyEqual(Vertex.Y, Middle, 1e-6))
				{
					++OnMiddle;
					TestTrue(*FString::Printf(TEXT("Water over the ground at x %.0f"), Vertex.X),
						Vertex.Z >= TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(Vertex)) - 1e-6);
				}
				// The surface rolls over the lip as the ground does, within the same reach on both sides.
				if (Vertex.X < Step - 0.7 * Layout.TileSize) TestEqual(TEXT("Flat above the drop"), Vertex.Z, Layout.LevelToZ(7) - Drop, 1e-6);
				if (Vertex.X > Step + 0.7 * Layout.TileSize) TestEqual(TEXT("Flat below the drop"), Vertex.Z, Layout.LevelToZ(3) - Drop, 1e-6);
			}
			TestTrue(TEXT("There is water along the middle"), OnMiddle > 0);
		});

		It("keeps a stream as wide and as deep down its steps as on the flat", [this]()
		{
			// A stream two tiles wide with banks two levels over it, down by two levels and then by one.
			auto Grid = MakeGrid({ TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG"), TEXT("WWWWWWWWWW"), TEXT("WWWWWWWWWW"), TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG") });
			SetHeights(Grid, { TEXT("9997654444"), TEXT("9997654444"), TEXT("7775432222"), TEXT("7775432222"), TEXT("9997654444"), TEXT("9997654444") });
			const auto Shape = MakeShape();
			const auto& Layout = Grid.GetLayout();
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), Layout.Size, Ground, Water);

			const double Cell = Layout.TileSize / Shape.Subdivisions;
			const int32 Columns = Layout.Size.X * Shape.Subdivisions;
			TArray<int32> Wet;
			Wet.SetNumZeroed(Columns + 1);
			// M_Water draws foam under about this depth, in levels.
			constexpr double FoamDepthLevels = 0.42;
			int32 OnMiddle = 0;
			for (int32 I = 0; I < Water.Positions.Num(); ++I)
			{
				const FVector& Vertex = Water.Positions[I];
				const int32 Column = FMath::RoundToInt32((Vertex.X - Layout.Origin.X) / Cell);
				if (!Wet.IsValidIndex(Column)) continue;
				Wet[Column] += Vertex.Z > TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(Vertex)) ? 1 : 0;
				if (FMath::IsNearlyEqual(Vertex.Y, Layout.Origin.Y + 3.0 * Layout.TileSize, 1e-6))
				{
					++OnMiddle;
					TestTrue(*FString::Printf(TEXT("Deep water down the middle at x %.0f"), Vertex.X), Water.UV1[I].X > FoamDepthLevels);
				}
			}
			TestTrue(TEXT("There is water along the middle"), OnMiddle > 0);

			// Clear of the ends of the grid.
			int32 Narrowest = MAX_int32, Widest = 0;
			for (int32 Column = Shape.Subdivisions; Column <= Columns - Shape.Subdivisions; ++Column)
			{
				Narrowest = FMath::Min(Narrowest, Wet[Column]);
				Widest = FMath::Max(Widest, Wet[Column]);
			}
			TestTrue(*FString::Printf(TEXT("Wet across between %d and %d samples"), Narrowest, Widest), Widest - Narrowest <= 2);
		});

		It("keeps a narrow fall from pinching at its steps", [this]()
		{
			// One tile wide, a level down every tile, its banks one level over it.
			auto Grid = MakeGrid({ TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG"), TEXT("WWWWWWWWWW"), TEXT("GGGGGGGGGG"), TEXT("GGGGGGGGGG") });
			SetHeights(Grid, { TEXT("9987654322"), TEXT("9987654322"), TEXT("8876543211"), TEXT("9987654322"), TEXT("9987654322") });
			const auto Shape = MakeShape();
			const auto& Layout = Grid.GetLayout();
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), Layout.Size, Ground, Water);

			const double Cell = Layout.TileSize / Shape.Subdivisions;
			TArray<int32> Wet;
			Wet.SetNumZeroed(Layout.Size.X * Shape.Subdivisions + 1);
			for (const FVector& Vertex : Water.Positions)
			{
				const int32 Column = FMath::RoundToInt32((Vertex.X - Layout.Origin.X) / Cell);
				if (Wet.IsValidIndex(Column)) Wet[Column] += Vertex.Z > TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(Vertex)) ? 1 : 0;
			}
			// Clear of the ends of the grid.
			int32 Narrowest = MAX_int32, Widest = 0;
			for (int32 Column = 2 * Shape.Subdivisions; Column <= (Layout.Size.X - 2) * Shape.Subdivisions; ++Column)
			{
				Narrowest = FMath::Min(Narrowest, Wet[Column]);
				Widest = FMath::Max(Widest, Wet[Column]);
			}
			TestTrue(*FString::Printf(TEXT("Wet across between %d and %d samples"), Narrowest, Widest), Narrowest >= 3 && Widest - Narrowest <= 2);
		});

		It("does not join water on two levels across land", [this]()
		{
			auto Grid = MakeGrid({ TEXT("WWGWW"), TEXT("WWGWW"), TEXT("WWGWW") });
			SetHeights(Grid, { TEXT("55522"), TEXT("55522"), TEXT("55522") });
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, MakeShape(0.1f), MakePalette(), FIntPoint(0, 0), Grid.GetSize(), Ground, Water);
			for (int32 I = 0; I + 2 < Water.Triangles.Num(); I += 3)
			{
				const double Z = Water.Positions[Water.Triangles[I]].Z;
				TestTrue(TEXT("Every triangle is level"), FMath::IsNearlyEqual(Water.Positions[Water.Triangles[I + 1]].Z, Z, 1e-6)
					&& FMath::IsNearlyEqual(Water.Positions[Water.Triangles[I + 2]].Z, Z, 1e-6));
			}
		});

		It("builds no water where there is none", [this]()
		{
			const auto Grid = MakePlateau();
			FTileTerrainMesh Ground, Water;
			TileTerrain::BuildChunk(Grid, MakeShape(), MakePalette(), FIntPoint(0, 0), Grid.GetSize(), Ground, Water);
			TestEq(*this, TEXT("Water triangles"), Water.NumTriangles(), 0);
		});
	});

	Describe("Chunk mesh", [this]()
	{
		It("gives every tile its own grid of vertices and two triangles per cell", [this]()
		{
			const auto Grid = MakePlateau();
			const auto Shape = MakeShape();
			FTileTerrainMesh Mesh, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(2, 2), FIntPoint(5, 4), Mesh, Water);
			TestEq(*this, TEXT("Vertices (inner chunk, no skirt)"), Mesh.Positions.Num(), 6 * 25);
			TestEq(*this, TEXT("Triangles"), Mesh.NumTriangles(), 6 * 32);
			TestEq(*this, TEXT("Normals"), Mesh.Normals.Num(), Mesh.Positions.Num());
			TestEq(*this, TEXT("Colours"), Mesh.Colors.Num(), Mesh.Positions.Num());
			TestEq(*this, TEXT("UV1"), Mesh.UV1.Num(), Mesh.Positions.Num());
		});

		It("faces every triangle the way its normals point", [this]()
		{
			const auto Grid = MakePlateau();
			FTileTerrainMesh Mesh, Water;
			TileTerrain::BuildChunk(Grid, MakeShape(0.12f), MakePalette(), FIntPoint(0, 0), Grid.GetSize(), Mesh, Water);
			TestEq(*this, TEXT("No water on the plateau"), Water.NumTriangles(), 0);
			for (int32 Index = 0; Index < Mesh.Triangles.Num(); Index += 3)
			{
				const auto& A = Mesh.Positions[Mesh.Triangles[Index]];
				const auto& B = Mesh.Positions[Mesh.Triangles[Index + 1]];
				const auto& C = Mesh.Positions[Mesh.Triangles[Index + 2]];
				const auto Face = (B - C) ^ (A - C);
				const FVector Normal = Mesh.Normals[Mesh.Triangles[Index]] + Mesh.Normals[Mesh.Triangles[Index + 1]] + Mesh.Normals[Mesh.Triangles[Index + 2]];
				if (!(Face.SizeSquared() > 1e-8) || !(FVector::DotProduct(Face, Normal) <= 0.0)) continue;

				AddError(FString::Printf(TEXT("Triangle %d faces away from its normals"), Index / 3));
				return;
			}
		});

		It("adds skirts only along the map's edges", [this]()
		{
			const auto Grid = MakePlateau();
			const auto Shape = MakeShape();
			FTileTerrainMesh Corner, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), FIntPoint(3, 3), Corner, Water);
			TestEq(*this, TEXT("Corner chunk: two skirts of 13 vertex pairs"), Corner.Positions.Num(), 9 * 25 + 2 * 2 * 13);
			TestTrue(TEXT("The skirt reaches below level 0"), Corner.Bounds.Min.Z < Grid.GetLayout().Origin.Z);
		});

		It("meets the next chunk with the same positions and normals, and GetSurfaceZ lies on its triangles", [this]()
		{
			const auto Grid = MakePlateau();
			const auto Shape = MakeShape(0.12f);
			const auto& Layout = Grid.GetLayout();

			FTileTerrainMesh West, East, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), FIntPoint(5, 9), West, Water);
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(5, 0), FIntPoint(9, 9), East, Water);

			// Every sample on the border X = 5 tiles.
			for (int32 Sample = 0; Sample <= 9 * Shape.Subdivisions; ++Sample)
			{
				const auto XY = FVector2D(5.0 * Layout.TileSize, Sample * Layout.TileSize / Shape.Subdivisions);
				int32 WestIndex = INDEX_NONE, EastIndex = INDEX_NONE;
				const auto* A = FindVertex(West, XY, &WestIndex);
				const auto* B = FindVertex(East, XY, &EastIndex);
				if (!A || !B)
				{
					AddError(FString::Printf(TEXT("No vertex at border sample %d"), Sample));
					return;
				}
				TestEqual(*FString::Printf(TEXT("Height at border sample %d"), Sample), A->Z, B->Z, 1e-9);
				TestTrue(*FString::Printf(TEXT("Normal at border sample %d"), Sample), West.Normals[WestIndex].Equals(East.Normals[EastIndex], 1e-9));
			}

			// GetSurfaceZ at the vertices and in between, against the mesh's triangles.
			for (int32 Index = 0; Index < West.Triangles.Num(); Index += 3 * 7)
			{
				const auto& A = West.Positions[West.Triangles[Index]];
				const auto& B = West.Positions[West.Triangles[Index + 1]];
				const auto& C = West.Positions[West.Triangles[Index + 2]];
				if (FMath::Abs(West.Normals[West.Triangles[Index]].Z) < 0.01) continue;
				const auto Middle = (A + B + C) / 3.0;
				TestEqual(*FString::Printf(TEXT("Surface at a vertex (%.1f, %.1f)"), A.X, A.Y), TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(A)), A.Z, 1e-6);
				TestEqual(*FString::Printf(TEXT("Surface inside triangle %d"), Index / 3), TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(Middle)), Middle.Z, 1e-6);
			}
		});

		It("paints flat ground with its tile's colour and steep ground with the cliff's", [this]()
		{
			const auto Grid = MakeStep();
			auto Shape = MakeShape();
			Shape.CliffAngleStart = 30.f;
			Shape.CliffAngleEnd = 45.f;
			const auto& Layout = Grid.GetLayout();
			FTileTerrainMesh Mesh, Water;
			TileTerrain::BuildChunk(Grid, Shape, MakePalette(), FIntPoint(0, 0), Grid.GetSize(), Mesh, Water);

			int32 Index = INDEX_NONE;
			FindVertex(Mesh, FVector2D(Layout.TileCenter(FIntPoint(1, 2))), &Index);
			TestTrue(TEXT("The top's middle is grass"), Index != INDEX_NONE && Mesh.Colors[Index].Equals(FLinearColor::Green));

			FindVertex(Mesh, FVector2D(4.0 * Layout.TileSize, Layout.TileCenter(FIntPoint(4, 2)).Y), &Index);
			TestTrue(TEXT("The bank's middle is cliff"), Index != INDEX_NONE && Mesh.Colors[Index].Equals(FLinearColor::Red, 0.05f));
		});

		It("colours a lone tile of another type in its middle", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGG"), TEXT("GDG"), TEXT("GGG") });
			const auto Tile = TileTerrain::GetColorTile(Grid, MakeShape(), FVector2D(1.5, 1.5));
			TestEq(*this, TEXT("Colour tile"), Tile, FIntPoint(1, 1));
		});
	});
}

#endif
