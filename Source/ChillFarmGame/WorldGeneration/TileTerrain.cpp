#include "TileTerrain.h"

#include "TileGrid.h"
#include "TileData.h"
#include "TilePuddles.h"
#include "TileWaterBanks.h"


namespace TileTerrainPrivate
{
	// Salts of the two wobble noises, one per axis.
	constexpr uint32 WobbleSaltX = 0x2f6b1a37u;
	constexpr uint32 WobbleSaltY = 0x91c4e5d3u;

	// Where the blurred ramp field is at least 1 / RampKeep, the blurred height is kept unterraced.
	constexpr double RampKeep = 2.0;

	// Water reaches this far past its tiles under the shore, in tiles.
	constexpr double WaterReach = 1.0;

	uint32 HashCell(int32 InX, int32 InY, uint32 InSalt)
	{
		uint32 Hash = static_cast<uint32>(InX) * 0x8da6b343u ^ static_cast<uint32>(InY) * 0xd8163841u ^ InSalt * 0xcb1ab31fu;
		Hash ^= Hash >> 13;
		Hash *= 0x5bd1e995u;
		Hash ^= Hash >> 15;
		return Hash;
	}

	// Smooth value noise in -1..1, one random value per lattice cell corner.
	double ValueNoise(const FVector2D& InPoint, uint32 InSalt)
	{
		const double FloorX = FMath::FloorToDouble(InPoint.X);
		const double FloorY = FMath::FloorToDouble(InPoint.Y);
		const int32 X = static_cast<int32>(FloorX);
		const int32 Y = static_cast<int32>(FloorY);
		const double FracX = InPoint.X - FloorX;
		const double FracY = InPoint.Y - FloorY;
		const double U = FracX * FracX * (3.0 - 2.0 * FracX);
		const double V = FracY * FracY * (3.0 - 2.0 * FracY);

		const auto Corner = [InSalt](int32 InX, int32 InY)
		{
			return static_cast<double>(HashCell(InX, InY, InSalt) & 0xFFFFFFu) / 16777215.0 * 2.0 - 1.0;
		};
		const double North = FMath::Lerp(Corner(X, Y), Corner(X + 1, Y), U);
		const double South = FMath::Lerp(Corner(X, Y + 1), Corner(X + 1, Y + 1), U);
		return FMath::Lerp(North, South, V);
	}

	FVector2D Wobble(const FTileTerrainShape& InShape, const FVector2D& InTilePoint)
	{
		if (InShape.EdgeWobble <= 0.f) return InTilePoint;
		const FVector2D Noise = InTilePoint / FMath::Max(InShape.WobbleScale, 0.01f);
		return InTilePoint + FVector2D(ValueNoise(Noise, WobbleSaltX), ValueNoise(Noise, WobbleSaltY)) * InShape.EdgeWobble;
	}

	// The map tile containing a point in tiles, clamped to the map, and where in it the point is (0..1).
	FIntPoint ClampedTile(const FTileGrid& InGrid, const FVector2D& InTilePoint, double& OutU, double& OutV)
	{
		const FIntPoint Size = InGrid.GetSize();
		const FIntPoint Tile(
			FMath::Clamp(FMath::FloorToInt32(InTilePoint.X), 0, Size.X - 1),
			FMath::Clamp(FMath::FloorToInt32(InTilePoint.Y), 0, Size.Y - 1));
		OutU = FMath::Clamp(InTilePoint.X - Tile.X, 0.0, 1.0);
		OutV = FMath::Clamp(InTilePoint.Y - Tile.Y, 0.0, 1.0);
		return Tile;
	}

	// The level of a tile's sharp surface at (U, V) inside it.
	double TileSurfaceLevel(const FTileData& InTile, const FTileTerrainShape& InShape, double InU, double InV)
	{
		if (!InTile.IsGenerated()) return 0.0;
		if (InTile.IsWater()) return static_cast<double>(InTile.Height) - InShape.WaterBedDepth;
		if (!InTile.IsSlope()) return InTile.Height;

		const auto Corner = [&InTile](ETileCorner InCorner) { return InTile.HasRaisedCorner(InCorner) ? 1.0 : 0.0; };
		const double North = FMath::Lerp(Corner(ETileCorner::NorthWest), Corner(ETileCorner::NorthEast), InU);
		const double South = FMath::Lerp(Corner(ETileCorner::SouthWest), Corner(ETileCorner::SouthEast), InU);
		return static_cast<double>(InTile.Height) + FMath::Lerp(North, South, InV);
	}

	// A ramp next to a flat tile that the ramp flares into: a slope raised along one edge, beside the tile
	// (its uphill direction across the offset to it), at most a level below it. Its surface at (U, V)
	// of the flat tile, carried over the shared edge.
	bool FindFlaringRamp(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntPoint& InTile, const FTileData& InData, double InU, double InV, double& OutLevel)
	{
		if (InShape.RampFlare <= 0.f || !InData.IsGenerated() || InData.IsWater() || InData.IsSlope()) return false;

		for (const FIntPoint& Offset : FTileGrid::GetCardinalOffsets())
		{
			const double ToEdge = Offset.X > 0 ? 1.0 - InU : Offset.X < 0 ? InU : Offset.Y > 0 ? 1.0 - InV : InV;
			if (ToEdge >= InShape.RampFlare) continue;

			const FTileData* Ramp = InGrid.FindTile(InTile + Offset);
			if (!Ramp || !Ramp->IsGenerated() || Ramp->IsWater()) continue;
			if (TileData::GetSlopeShape(Ramp->Slope) != ETileSlopeShape::Edge) continue;
			const FIntPoint Uphill = TileData::GetSlopeFacing(Ramp->Slope);
			if (Uphill.X * Offset.X + Uphill.Y * Offset.Y != 0) continue;
			if (InData.Height != Ramp->Height && InData.Height != Ramp->Height + 1) continue;

			const double RampU = Offset.X > 0 ? 0.0 : Offset.X < 0 ? 1.0 : InU;
			const double RampV = Offset.Y > 0 ? 0.0 : Offset.Y < 0 ? 1.0 : InV;
			OutLevel = TileSurfaceLevel(*Ramp, InShape, RampU, RampV);
			return true;
		}
		return false;
	}

	// The sharp level and ramp field at a point (already wobbled).
	void PointFields(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint, double& OutLevel, double& OutRamp)
	{
		double U, V;
		const FIntPoint TileXY = ClampedTile(InGrid, InTilePoint, U, V);
		const FTileData& Tile = InGrid.GetTile(TileXY);
		if (FindFlaringRamp(InGrid, InShape, TileXY, Tile, U, V, OutLevel))
		{
			OutRamp = 1.0;
			return;
		}
		OutLevel = TileSurfaceLevel(Tile, InShape, U, V);
		OutRamp = Tile.IsGenerated() && !Tile.IsWater() && Tile.IsSlope() ? 1.0 : 0.0;
	}

	// Steps 1 and 2: both fields averaged over a square a quarter sample across each way, so a point on
	// a tile edge gets the mean of both sides instead of whichever tile the rounding picks.
	void SharpFields(const FTileGrid& InGrid, const FTileTerrainShape& InShape, int32 InSubdivisions, const FVector2D& InTilePoint, double& OutLevel, double& OutRamp)
	{
		const FVector2D Centre = Wobble(InShape, InTilePoint);
		const double Offset = 0.25 / InSubdivisions;
		const FVector2D Offsets[4] = { FVector2D(-Offset, -Offset), FVector2D(Offset, -Offset), FVector2D(-Offset, Offset), FVector2D(Offset, Offset) };
		OutLevel = 0.0;
		OutRamp = 0.0;
		for (const FVector2D& Each : Offsets)
		{
			double Level, Ramp;
			PointFields(InGrid, InShape, Centre + Each, Level, Ramp);
			OutLevel += 0.25 * Level;
			OutRamp += 0.25 * Ramp;
		}
	}

	int32 GetSubdivisions(const FTileTerrainShape& InShape) { return FMath::Clamp(InShape.Subdivisions, 1, 8); }

	// Normalised Gaussian weights from -Radius to Radius, in samples.
	TArray<double> MakeKernel(const FTileTerrainShape& InShape)
	{
		const double Sigma = static_cast<double>(InShape.Softness) * GetSubdivisions(InShape);
		if (Sigma < 1e-3) return { 1.0 };

		const int32 Radius = FMath::CeilToInt32(3.0 * Sigma);
		TArray<double> Weights;
		Weights.SetNum(2 * Radius + 1);
		double Sum = 0.0;
		for (int32 Offset = -Radius; Offset <= Radius; ++Offset)
		{
			const double Weight = FMath::Exp(-static_cast<double>(Offset * Offset) / (2.0 * Sigma * Sigma));
			Weights[Offset + Radius] = Weight;
			Sum += Weight;
		}
		for (double& Weight : Weights) Weight /= Sum;
		return Weights;
	}

	// Step 4 for one level: how much of a level a point gets from the blurred share of ground at or
	// above it, pulled back to 0 or 1 except around the half-way line, where it rolls over.
	double RoundShare(double InShare, double InRoundness)
	{
		// Fully covered or fully clear stays exactly 1 or 0, whatever rounding the blur's sum left.
		if (InShare >= 1.0 - 1e-9) return 1.0;
		if (InShare <= 1e-9) return 0.0;
		if (InRoundness <= 0.0) return InShare >= 0.5 ? 1.0 : 0.0;
		return FMath::SmoothStep(0.5 - InRoundness, 0.5 + InRoundness, InShare);
	}

	// Separable blur of a window (WindowSize, row by row) into OutSize = WindowSize - 2 * Radius.
	void Blur(const TArray<double>& InKernel, const TArray<double>& InWindow, const FIntPoint& InWindowSize, const FIntPoint& InOutSize, TArray<double>& OutValues)
	{
		TArray<double> Rows;
		Rows.SetNumUninitialized(InOutSize.X * InWindowSize.Y);
		for (int32 Y = 0; Y < InWindowSize.Y; ++Y)
		{
			for (int32 X = 0; X < InOutSize.X; ++X)
			{
				double Sum = 0.0;
				for (int32 K = 0; K < InKernel.Num(); ++K) Sum += InKernel[K] * InWindow[(X + K) + Y * InWindowSize.X];
				Rows[X + Y * InOutSize.X] = Sum;
			}
		}

		OutValues.SetNumUninitialized(InOutSize.X * InOutSize.Y);
		for (int32 Y = 0; Y < InOutSize.Y; ++Y)
		{
			for (int32 X = 0; X < InOutSize.X; ++X)
			{
				double Sum = 0.0;
				for (int32 K = 0; K < InKernel.Num(); ++K) Sum += InKernel[K] * Rows[X + (Y + K) * InOutSize.X];
				OutValues[X + Y * InOutSize.X] = Sum;
			}
		}
	}

	// The level of the water nearest a point (in tiles) if a water tile is within WaterReach of it.
	TOptional<int32> FindWaterLevel(const FTileGrid& InGrid, const FVector2D& InTilePoint)
	{
		const FIntPoint Centre(FMath::FloorToInt32(InTilePoint.X), FMath::FloorToInt32(InTilePoint.Y));
		const int32 Reach = FMath::CeilToInt32(WaterReach);
		double Best = WaterReach + 1e-9;
		TOptional<int32> Level;
		for (int32 DY = -Reach - 1; DY <= Reach; ++DY)
		{
			for (int32 DX = -Reach - 1; DX <= Reach; ++DX)
			{
				const FIntPoint Tile = Centre + FIntPoint(DX, DY);
				const FTileData* Data = InGrid.FindTile(Tile);
				if (!Data || !Data->IsWater()) continue;

				const double OutX = FMath::Max3(Tile.X - InTilePoint.X, 0.0, InTilePoint.X - (Tile.X + 1));
				const double OutY = FMath::Max3(Tile.Y - InTilePoint.Y, 0.0, InTilePoint.Y - (Tile.Y + 1));
				const double Distance = FMath::Sqrt(OutX * OutX + OutY * OutY);
				// The nearest water; on a tie (a point on both), the lower one, the same from every side.
				if (Distance < Best - 1e-9 || (Distance < Best + 1e-9 && Level.IsSet() && Data->Height < Level.GetValue()))
				{
					Best = Distance;
					Level = Data->Height;
				}
			}
		}
		return Level;
	}

	// One tile type (watered counts as its own) and how much it weighs at a point, for the colour.
	struct FColorKey
	{
		int32 Key = 0;
		double Weight = 0.0;

		// The tile of this type that weighs most there.
		FIntPoint Tile = FIntPoint::ZeroValue;
		double TileWeight = 0.0;
	};

	int32 MakeColorKey(const FTileData& InTile) { return static_cast<int32>(InTile.Type) * 2 + (InTile.HasFlag(ETileFlags::Watered) ? 1 : 0); }

	// The types around a (wobbled) point and their weights, which add up to 1. Each of the four tiles
	// whose centres surround the point weighs from 1 at its own centre to 0 at its neighbours', along a
	// smoothstep each way. So a tile's middle is always its own type, a lone tile reads as a rounded
	// square, a diagonal stair of tiles as one gently waving border, and the inside corner of an L as a curve.
	int32 GatherColorKeys(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint, FColorKey (&OutKeys)[4])
	{
		const FVector2D Point = Wobble(InShape, InTilePoint) - FVector2D(0.5, 0.5);
		const FIntPoint Size = InGrid.GetSize();
		const int32 X0 = FMath::FloorToInt32(Point.X);
		const int32 Y0 = FMath::FloorToInt32(Point.Y);
		const double FX = FMath::SmoothStep(0.0, 1.0, Point.X - X0);
		const double FY = FMath::SmoothStep(0.0, 1.0, Point.Y - Y0);

		int32 Num = 0;
		for (int32 DY = 0; DY <= 1; ++DY)
		{
			for (int32 DX = 0; DX <= 1; ++DX)
			{
				const double Weight = (DX ? FX : 1.0 - FX) * (DY ? FY : 1.0 - FY);
				if (Weight <= 0.0) continue;
				const FIntPoint Tile(FMath::Clamp(X0 + DX, 0, Size.X - 1), FMath::Clamp(Y0 + DY, 0, Size.Y - 1));
				const FTileData& Data = InGrid.GetTile(Tile);
				if (!Data.IsGenerated()) continue;

				const int32 Key = MakeColorKey(Data);
				int32 Index = 0;
				while (Index < Num && OutKeys[Index].Key != Key) ++Index;
				if (Index == Num) OutKeys[Num++] = FColorKey{ Key };
				FColorKey& Entry = OutKeys[Index];
				Entry.Weight += Weight;
				if (Weight > Entry.TileWeight)
				{
					Entry.TileWeight = Weight;
					Entry.Tile = Tile;
				}
			}
		}
		return Num;
	}

	// The heaviest of the gathered types; the first one on a tie.
	int32 FindHeaviest(const FColorKey (&InKeys)[4], int32 InNum)
	{
		int32 Best = 0;
		for (int32 Index = 1; Index < InNum; ++Index)
		{
			if (InKeys[Index].Weight > InKeys[Best].Weight + 1e-12) Best = Index;
		}
		return Best;
	}

	FLinearColor GetKeyColor(const FTileTerrainPalette& InPalette, int32 InKey)
	{
		const int32 Type = InKey / 2;
		if (Type == static_cast<int32>(ETileType::Water)) return InPalette.WaterBed;
		if (Type < 0 || Type >= UE_ARRAY_COUNT(InPalette.Types)) return InPalette.Cliff;
		return (InKey & 1) ? InPalette.WateredTypes[Type] : InPalette.Types[Type];
	}

	// The ground's colour at a point in tiles: the types' colours, weighted by their weights raised to
	// 1 / ColorSoftness, so the heaviest type takes over quickly on either side of a border while the
	// border itself is a short blend instead of the mesh's stair steps.
	FLinearColor GetGroundColor(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette, const FVector2D& InTilePoint)
	{
		FColorKey Keys[4];
		const int32 Num = GatherColorKeys(InGrid, InShape, InTilePoint, Keys);
		if (Num == 0) return InPalette.Cliff;

		const double Softness = FMath::Clamp(static_cast<double>(InShape.ColorSoftness), 0.0, 1.0);
		if (Num == 1 || Softness <= 1e-3) return GetKeyColor(InPalette, Keys[FindHeaviest(Keys, Num)].Key);

		const double Power = 1.0 / Softness;
		FLinearColor Sum = FLinearColor::Transparent;
		double Total = 0.0;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const double Weight = FMath::Pow(Keys[Index].Weight, Power);
			Sum += GetKeyColor(InPalette, Keys[Index].Key) * static_cast<float>(Weight);
			Total += Weight;
		}
		return Total > 0.0 ? Sum / static_cast<float>(Total) : GetKeyColor(InPalette, Keys[FindHeaviest(Keys, Num)].Key);
	}

	// Adds a quad A B C D (in order around it) facing InFacing.
	void AddQuad(TArray<int32>& OutTriangles, int32 InA, int32 InB, int32 InC, int32 InD, const TArray<FVector>& InPositions, const FVector& InFacing)
	{
		// UE's front face: (P1 - P2) x (P0 - P2) points out of it.
		const FVector& A = InPositions[InA];
		const FVector& B = InPositions[InB];
		const FVector& C = InPositions[InC];
		const bool bFlip = FVector::DotProduct((B - C) ^ (A - C), InFacing) < 0.0;
		if (!bFlip) OutTriangles.Append({ InA, InB, InC, InA, InC, InD });
		else        OutTriangles.Append({ InA, InC, InB, InA, InD, InC });
	}
}

double TileTerrain::GetSharpLevel(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint)
{
	using namespace TileTerrainPrivate;
	if (InGrid.GetLayout().IsEmpty()) return 0.0;
	double Level, Ramp;
	SharpFields(InGrid, InShape, GetSubdivisions(InShape), InTilePoint, Level, Ramp);
	return Level;
}

FIntPoint TileTerrain::GetColorTile(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint)
{
	using namespace TileTerrainPrivate;

	FColorKey Keys[4];
	const int32 Num = GatherColorKeys(InGrid, InShape, InTilePoint, Keys);
	if (Num > 0) return Keys[FindHeaviest(Keys, Num)].Tile;

	double U, V;
	return ClampedTile(InGrid, Wobble(InShape, InTilePoint), U, V);
}

void TileTerrain::ComputeLevels(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntPoint& InMin, const FIntPoint& InMax, TArray<double>& OutLevels)
{
	using namespace TileTerrainPrivate;

	const int32 Subdivisions = GetSubdivisions(InShape);
	const TArray<double> Kernel = MakeKernel(InShape);
	const int32 Radius = Kernel.Num() / 2;
	const FIntPoint OutSize(InMax.X - InMin.X + 1, InMax.Y - InMin.Y + 1);
	OutLevels.Reset();
	if (OutSize.X <= 0 || OutSize.Y <= 0 || InGrid.GetLayout().IsEmpty()) return;

	// Sharp fields over the window plus the kernel's reach.
	const FIntPoint WindowMin = InMin - FIntPoint(Radius, Radius);
	const FIntPoint WindowSize = OutSize + FIntPoint(2 * Radius, 2 * Radius);
	TArray<double> SharpLevels, SharpRamps;
	SharpLevels.SetNumUninitialized(WindowSize.X * WindowSize.Y);
	SharpRamps.SetNumUninitialized(WindowSize.X * WindowSize.Y);
	for (int32 Y = 0; Y < WindowSize.Y; ++Y)
	{
		for (int32 X = 0; X < WindowSize.X; ++X)
		{
			const FVector2D Point(static_cast<double>(WindowMin.X + X) / Subdivisions, static_cast<double>(WindowMin.Y + Y) / Subdivisions);
			SharpFields(InGrid, InShape, Subdivisions, Point, SharpLevels[X + Y * WindowSize.X], SharpRamps[X + Y * WindowSize.X]);
		}
	}

	TArray<double> Blurred, Ramps;
	Blur(Kernel, SharpLevels, WindowSize, OutSize, Blurred);
	Blur(Kernel, SharpRamps, WindowSize, OutSize, Ramps);

	// Terracing, one level at a time: the ground at or above level N is blurred and pulled back to 0 or
	// 1 around its own half-way line, and the levels are added up. Every outline is rounded on its own,
	// so a tile in the corner of a plateau that drops several levels stays as flat as one that drops one,
	// and a drop of several levels is one steep bank instead of a stair of thin ledges.
	double MinLevel = TNumericLimits<double>::Max();
	double MaxLevel = TNumericLimits<double>::Lowest();
	for (const double Level : SharpLevels)
	{
		MinLevel = FMath::Min(MinLevel, Level);
		MaxLevel = FMath::Max(MaxLevel, Level);
	}
	const int32 Lowest = FMath::FloorToInt32(MinLevel);
	const int32 Highest = FMath::CeilToInt32(MaxLevel);

	// The first sum is the lowest whole level: a level at or below the window's lowest ground covers
	// every sample (its rounded share is exactly 1), so any window that reaches lower adds the same.
	OutLevels.Init(static_cast<double>(Lowest), OutSize.X * OutSize.Y);
	const double Roundness = FMath::Clamp(static_cast<double>(InShape.BankRoundness), 0.0, 0.5);
	TArray<double> Above, AboveBlurred;
	Above.SetNumUninitialized(SharpLevels.Num());
	for (int32 Level = Lowest + 1; Level <= Highest; ++Level)
	{
		for (int32 Index = 0; Index < SharpLevels.Num(); ++Index) Above[Index] = FMath::Clamp(SharpLevels[Index] - (Level - 1), 0.0, 1.0);
		Blur(Kernel, Above, WindowSize, OutSize, AboveBlurred);
		for (int32 Index = 0; Index < OutLevels.Num(); ++Index) OutLevels[Index] += RoundShare(AboveBlurred[Index], Roundness);
	}

	// Slopes keep the plain blurred height, so they stay slopes.
	for (int32 Index = 0; Index < OutLevels.Num(); ++Index)
	{
		OutLevels[Index] = FMath::Lerp(OutLevels[Index], Blurred[Index], FMath::Clamp(Ramps[Index] * RampKeep, 0.0, 1.0));
	}
}

double TileTerrain::GetSurfaceZ(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InWorldXY)
{
	using namespace TileTerrainPrivate;

	const FTileGridLayout& Layout = InGrid.GetLayout();
	const int32 Subdivisions = GetSubdivisions(InShape);
	const FVector2D Samples = (InWorldXY - FVector2D(Layout.Origin.X, Layout.Origin.Y)) / Layout.TileSize * Subdivisions;
	const FIntPoint Cell(FMath::FloorToInt32(Samples.X), FMath::FloorToInt32(Samples.Y));
	const double U = Samples.X - Cell.X;
	const double V = Samples.Y - Cell.Y;

	TArray<double> Levels;
	ComputeLevels(InGrid, InShape, Cell, Cell + FIntPoint(1, 1), Levels);
	if (Levels.Num() != 4) return Layout.Origin.Z;
	const double L00 = Levels[0], L10 = Levels[1], L01 = Levels[2], L11 = Levels[3];

	// The two triangles of BuildChunk's cells: (0,0) (0,1) (1,0) and (1,0) (0,1) (1,1).
	const double Level = U + V <= 1.0
		? L00 + U * (L10 - L00) + V * (L01 - L00)
		: L11 + (1.0 - U) * (L01 - L11) + (1.0 - V) * (L10 - L11);
	return Layout.Origin.Z + Level * Layout.LevelHeight;
}

void TileTerrain::BuildChunk(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette,
	const FIntPoint& InFirst, const FIntPoint& InEnd, FTileTerrainMesh& OutGround, FTileTerrainMesh& OutWater, float InWaterBankMaxDistance)
{
	using namespace TileTerrainPrivate;

	OutGround = FTileTerrainMesh();
	OutWater = FTileTerrainMesh();
	const FTileGridLayout& Layout = InGrid.GetLayout();
	if (Layout.IsEmpty() || InEnd.X <= InFirst.X || InEnd.Y <= InFirst.Y) return;

	const int32 Subdivisions = GetSubdivisions(InShape);
	const double Spacing = Layout.TileSize / Subdivisions;

	// Levels of every sample the chunk's vertices use, plus one more around them for the normals.
	const FIntPoint Min = InFirst * Subdivisions - FIntPoint(1, 1);
	const FIntPoint Max = InEnd * Subdivisions + FIntPoint(1, 1);
	const int32 Stride = Max.X - Min.X + 1;
	TArray<double> Levels;
	ComputeLevels(InGrid, InShape, Min, Max, Levels);
	const auto Level = [&](int32 InX, int32 InY) { return Levels[(InX - Min.X) + (InY - Min.Y) * Stride]; };

	const auto Position = [&](int32 InX, int32 InY)
	{
		return FVector(Layout.Origin.X + InX * Spacing, Layout.Origin.Y + InY * Spacing, Layout.Origin.Z + Level(InX, InY) * Layout.LevelHeight);
	};

	// Normals and colours per sample, shared by the tiles that meet there.
	const FIntPoint First = InFirst * Subdivisions;
	const FIntPoint Count = (InEnd - InFirst) * Subdivisions + FIntPoint(1, 1);
	const auto SampleIndex = [&](int32 InX, int32 InY) { return (InX - First.X) + (InY - First.Y) * Count.X; };

	const double CliffStart = FMath::Cos(FMath::DegreesToRadians(FMath::Min(InShape.CliffAngleStart, InShape.CliffAngleEnd)));
	const double CliffEnd = FMath::Cos(FMath::DegreesToRadians(FMath::Max(InShape.CliffAngleStart, InShape.CliffAngleEnd)));
	TArray<FVector> SampleNormals;
	TArray<FLinearColor> SampleColors;
	SampleNormals.SetNumUninitialized(Count.X * Count.Y);
	SampleColors.SetNumUninitialized(Count.X * Count.Y);
	for (int32 Y = First.Y; Y < First.Y + Count.Y; ++Y)
	{
		for (int32 X = First.X; X < First.X + Count.X; ++X)
		{
			const double SlopeX = (Level(X + 1, Y) - Level(X - 1, Y)) * Layout.LevelHeight / (2.0 * Spacing);
			const double SlopeY = (Level(X, Y + 1) - Level(X, Y - 1)) * Layout.LevelHeight / (2.0 * Spacing);
			const FVector Normal = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();

			const FLinearColor Color = GetGroundColor(InGrid, InShape, InPalette, FVector2D(static_cast<double>(X) / Subdivisions, static_cast<double>(Y) / Subdivisions));

			// Up-facing Z falls from 1 as the ground steepens; cos of the angle, so Start is the larger value.
			const float Steep = CliffStart > CliffEnd
				? static_cast<float>(FMath::SmoothStep(0.0, 1.0, (CliffStart - Normal.Z) / (CliffStart - CliffEnd)))
				: (Normal.Z < CliffStart ? 1.f : 0.f);

			SampleNormals[SampleIndex(X, Y)] = Normal;
			SampleColors[SampleIndex(X, Y)] = FMath::Lerp(Color, InPalette.Cliff, Steep);
		}
	}

	// The ground: every tile its own (Subdivisions + 1)^2 vertices, so UV1 carries the tile's own puddles.
	const int32 VerticesPerTile = (Subdivisions + 1) * (Subdivisions + 1);
	const int32 NumTiles = (InEnd.X - InFirst.X) * (InEnd.Y - InFirst.Y);
	OutGround.Positions.Reserve(NumTiles * VerticesPerTile);
	OutGround.Normals.Reserve(NumTiles * VerticesPerTile);
	OutGround.UV0.Reserve(NumTiles * VerticesPerTile);
	OutGround.UV1.Reserve(NumTiles * VerticesPerTile);
	OutGround.Colors.Reserve(NumTiles * VerticesPerTile);
	OutGround.Triangles.Reserve(NumTiles * Subdivisions * Subdivisions * 6);

	for (int32 TileY = InFirst.Y; TileY < InEnd.Y; ++TileY)
	{
		for (int32 TileX = InFirst.X; TileX < InEnd.X; ++TileX)
		{
			const FIntPoint Tile(TileX, TileY);
			float Puddles[TilePuddles::NumCustomDataFloats] = { 0.f, 0.f };
			if (TilePuddles::CanHoldWater(InGrid.GetTile(Tile))) TilePuddles::MakeCustomData(InGrid, Tile, Puddles);
			const FVector2D PuddleUV(Puddles[0], Puddles[1]);

			const int32 Base = OutGround.Positions.Num();
			for (int32 B = 0; B <= Subdivisions; ++B)
			{
				for (int32 A = 0; A <= Subdivisions; ++A)
				{
					const int32 X = TileX * Subdivisions + A;
					const int32 Y = TileY * Subdivisions + B;
					OutGround.Positions.Add(Position(X, Y));
					OutGround.Normals.Add(SampleNormals[SampleIndex(X, Y)]);
					OutGround.UV0.Emplace(static_cast<double>(X) / Subdivisions, static_cast<double>(Y) / Subdivisions);
					OutGround.UV1.Add(PuddleUV);
					OutGround.Colors.Add(SampleColors[SampleIndex(X, Y)]);
				}
			}

			// Cells split from (1, 0) to (0, 1); GetSurfaceZ interpolates on the same triangles.
			const auto Index = [Base, Subdivisions](int32 InA, int32 InB) { return Base + InA + InB * (Subdivisions + 1); };
			for (int32 B = 0; B < Subdivisions; ++B)
			{
				for (int32 A = 0; A < Subdivisions; ++A)
				{
					OutGround.Triangles.Append({ Index(A, B), Index(A, B + 1), Index(A + 1, B) });
					OutGround.Triangles.Append({ Index(A + 1, B), Index(A, B + 1), Index(A + 1, B + 1) });
				}
			}
		}
	}

	// Skirts down below level 0 along the map's edges, so a raised map does not show its underside.
	const double BottomZ = Layout.Origin.Z - 0.5 * Layout.LevelHeight;
	const auto AddSkirt = [&](const FIntPoint& InStart, const FIntPoint& InStep, int32 InCount, const FVector& InOutward)
	{
		const int32 Base = OutGround.Positions.Num();
		for (int32 Step = 0; Step <= InCount; ++Step)
		{
			const FIntPoint Sample = InStart + InStep * Step;
			const FVector Top = Position(Sample.X, Sample.Y);
			for (const FVector& Vertex : { Top, FVector(Top.X, Top.Y, FMath::Min(BottomZ, Top.Z)) })
			{
				OutGround.Positions.Add(Vertex);
				OutGround.Normals.Add(InOutward);
				OutGround.UV0.Emplace(Vertex.X / Layout.TileSize, Vertex.Z / Layout.TileSize);
				OutGround.UV1.Add(FVector2D::ZeroVector);
				OutGround.Colors.Add(InPalette.Cliff);
			}
		}
		for (int32 Step = 0; Step < InCount; ++Step)
		{
			const int32 Top0 = Base + Step * 2;
			AddQuad(OutGround.Triangles, Top0, Top0 + 2, Top0 + 3, Top0 + 1, OutGround.Positions, InOutward);
		}
	};

	const FIntPoint Size = Layout.Size;
	if (InFirst.Y == 0)    AddSkirt(First, FIntPoint(1, 0), Count.X - 1, FVector(0, -1, 0));
	if (InEnd.Y == Size.Y) AddSkirt(FIntPoint(First.X, InEnd.Y * Subdivisions), FIntPoint(1, 0), Count.X - 1, FVector(0, 1, 0));
	if (InFirst.X == 0)    AddSkirt(First, FIntPoint(0, 1), Count.Y - 1, FVector(-1, 0, 0));
	if (InEnd.X == Size.X) AddSkirt(FIntPoint(InEnd.X * Subdivisions, First.Y), FIntPoint(0, 1), Count.Y - 1, FVector(1, 0, 0));

	for (const FVector& Vertex : OutGround.Positions) OutGround.Bounds += Vertex;

	// The water: a flat sheet per body of water on the same samples, wherever water is near, kept only
	// in cells where the ground dips below it.
	TArray<TOptional<int32>> WaterLevels;
	WaterLevels.SetNum(Count.X * Count.Y);
	bool bAnyWater = false;
	for (int32 Y = First.Y; Y < First.Y + Count.Y; ++Y)
	{
		for (int32 X = First.X; X < First.X + Count.X; ++X)
		{
			TOptional<int32>& WaterLevel = WaterLevels[SampleIndex(X, Y)];
			WaterLevel = FindWaterLevel(InGrid, FVector2D(static_cast<double>(X) / Subdivisions, static_cast<double>(Y) / Subdivisions));
			bAnyWater |= WaterLevel.IsSet();
		}
	}
	if (!bAnyWater) return;

	const FTileWaterBankField Banks = FTileWaterBankField::Compute(InGrid, InFirst, InEnd, InWaterBankMaxDistance);
	const auto Depth = [&](int32 InX, int32 InY)
	{
		return static_cast<double>(WaterLevels[SampleIndex(InX, InY)].GetValue()) - InShape.WaterSurfaceDrop - Level(InX, InY);
	};

	TArray<int32> WaterVertex;
	WaterVertex.Init(INDEX_NONE, Count.X * Count.Y);
	const auto AddWaterVertex = [&](int32 InX, int32 InY)
	{
		int32& Index = WaterVertex[SampleIndex(InX, InY)];
		if (Index != INDEX_NONE) return Index;

		// The bank distance from the four corners of the tile the sample is in, like M_Water blends them.
		const FIntPoint Corner(FMath::FloorToInt32(static_cast<double>(InX) / Subdivisions), FMath::FloorToInt32(static_cast<double>(InY) / Subdivisions));
		const double U = static_cast<double>(InX) / Subdivisions - Corner.X;
		const double V = static_cast<double>(InY) / Subdivisions - Corner.Y;
		const auto Bank = [&](int32 InDX, int32 InDY) { return static_cast<double>(Banks.GetCornerDistance(Corner + FIntPoint(InDX, InDY))); };
		const double BankDistance = FMath::Lerp(FMath::Lerp(Bank(0, 0), Bank(1, 0), U), FMath::Lerp(Bank(0, 1), Bank(1, 1), U), V);

		const double SurfaceLevel = static_cast<double>(WaterLevels[SampleIndex(InX, InY)].GetValue()) - InShape.WaterSurfaceDrop;
		Index = OutWater.Positions.Add(FVector(Layout.Origin.X + InX * Spacing, Layout.Origin.Y + InY * Spacing, Layout.Origin.Z + SurfaceLevel * Layout.LevelHeight));
		OutWater.Normals.Add(FVector::UpVector);
		OutWater.UV0.Emplace(static_cast<double>(InX) / Subdivisions, static_cast<double>(InY) / Subdivisions);
		OutWater.UV1.Emplace(Depth(InX, InY), BankDistance);
		OutWater.Colors.Add(FLinearColor::White);
		return Index;
	};

	for (int32 Y = First.Y; Y < First.Y + Count.Y - 1; ++Y)
	{
		for (int32 X = First.X; X < First.X + Count.X - 1; ++X)
		{
			const TOptional<int32>& W00 = WaterLevels[SampleIndex(X, Y)];
			const TOptional<int32>& W10 = WaterLevels[SampleIndex(X + 1, Y)];
			const TOptional<int32>& W01 = WaterLevels[SampleIndex(X, Y + 1)];
			const TOptional<int32>& W11 = WaterLevels[SampleIndex(X + 1, Y + 1)];
			if (!W00.IsSet() || !W10.IsSet() || !W01.IsSet() || !W11.IsSet()) continue;
			if (W00.GetValue() != W10.GetValue() || W00.GetValue() != W01.GetValue() || W00.GetValue() != W11.GetValue()) continue;
			if (FMath::Max(FMath::Max(Depth(X, Y), Depth(X + 1, Y)), FMath::Max(Depth(X, Y + 1), Depth(X + 1, Y + 1))) <= 0.0) continue;

			const int32 I00 = AddWaterVertex(X, Y);
			const int32 I10 = AddWaterVertex(X + 1, Y);
			const int32 I01 = AddWaterVertex(X, Y + 1);
			const int32 I11 = AddWaterVertex(X + 1, Y + 1);
			OutWater.Triangles.Append({ I00, I01, I10, I10, I01, I11 });
		}
	}
	for (const FVector& Vertex : OutWater.Positions) OutWater.Bounds += Vertex;
}
