#include "TileTerrain.h"

#include "TileGrid.h"
#include "RegionRules.h"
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
		constexpr uint32 CellHashXMultiplier = 0x8da6b343u;
		constexpr uint32 CellHashYMultiplier = 0xd8163841u;
		constexpr uint32 CellHashSaltMultiplier = 0xcb1ab31fu;
		constexpr uint32 CellHashMixMultiplier = 0x5bd1e995u;
		uint32 Hash = static_cast<uint32>(InX) * CellHashXMultiplier ^ static_cast<uint32>(InY) * CellHashYMultiplier
			^ InSalt * CellHashSaltMultiplier;
		Hash ^= Hash >> 13;
		Hash *= CellHashMixMultiplier;
		Hash ^= Hash >> 15;
		return Hash;
	}

	// Smooth value noise in -1..1, one random value per lattice cell corner.
	double ValueNoise(const FVector2D& InPoint, uint32 InSalt)
	{
		const auto FloorX = FMath::FloorToDouble(InPoint.X);
		const auto FloorY = FMath::FloorToDouble(InPoint.Y);
		const int32 X = static_cast<int32>(FloorX);
		const int32 Y = static_cast<int32>(FloorY);
		const auto FracX = InPoint.X - FloorX;
		const auto FracY = InPoint.Y - FloorY;
		const auto U = FracX * FracX * (3.0 - 2.0 * FracX);
		const auto V = FracY * FracY * (3.0 - 2.0 * FracY);

		const auto Corner = [InSalt](int32 InX, int32 InY)
		{
			constexpr uint32 NoiseHashMask = 0xFFFFFFu;
			constexpr double MaxMaskedNoiseHash = 16777215.0;
			return static_cast<double>(HashCell(InX, InY, InSalt) & NoiseHashMask) / MaxMaskedNoiseHash * 2.0 - 1.0;
		};
		const auto North = FMath::Lerp(Corner(X, Y), Corner(X + 1, Y), U);
		const auto South = FMath::Lerp(Corner(X, Y + 1), Corner(X + 1, Y + 1), U);
		return FMath::Lerp(North, South, V);
	}

	FVector2D Wobble(const FTileTerrainShape& InShape, const FVector2D& InTilePoint)
	{
		if (InShape.EdgeWobble <= 0.f) return InTilePoint;
		constexpr float MinWobbleScaleTiles = 0.01f;
		const auto Noise = InTilePoint / FMath::Max(InShape.WobbleScale, MinWobbleScaleTiles);
		return InTilePoint + FVector2D(ValueNoise(Noise, WobbleSaltX), ValueNoise(Noise, WobbleSaltY)) * InShape.EdgeWobble;
	}

	// The map tile containing a point in tiles, clamped to the map, and where in it the point is (0..1).
	FIntPoint ClampedTile(const FTileGrid& InGrid, const FVector2D& InTilePoint, double& OutU, double& OutV)
	{
		const auto Size = InGrid.GetSize();
		const auto Tile = FIntPoint(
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
		const auto North = FMath::Lerp(Corner(ETileCorner::NorthWest), Corner(ETileCorner::NorthEast), InU);
		const auto South = FMath::Lerp(Corner(ETileCorner::SouthWest), Corner(ETileCorner::SouthEast), InU);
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
			const auto ToEdge = Offset.X > 0 ? 1.0 - InU : Offset.X < 0 ? InU : Offset.Y > 0 ? 1.0 - InV : InV;
			if (ToEdge >= InShape.RampFlare) continue;

			const auto* Ramp = InGrid.FindTile(InTile + Offset);
			if (!Ramp || !Ramp->IsGenerated() || Ramp->IsWater()) continue;
			if (TileData::GetSlopeShape(Ramp->Slope) != ETileSlopeShape::Edge) continue;
			const auto Uphill = TileData::GetSlopeFacing(Ramp->Slope);
			if (Uphill.X * Offset.X + Uphill.Y * Offset.Y != 0) continue;
			if (InData.Height != Ramp->Height && InData.Height != Ramp->Height + 1) continue;

			const auto RampU = Offset.X > 0 ? 0.0 : Offset.X < 0 ? 1.0 : InU;
			const auto RampV = Offset.Y > 0 ? 0.0 : Offset.Y < 0 ? 1.0 : InV;
			OutLevel = TileSurfaceLevel(*Ramp, InShape, RampU, RampV);
			return true;
		}
		return false;
	}

	// The sharp level and ramp field at a point (already wobbled).
	void PointFields(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint, double& OutLevel, double& OutRamp)
	{
		double U, V;
		const auto TileXY = ClampedTile(InGrid, InTilePoint, U, V);
		const auto& Tile = InGrid.GetTile(TileXY);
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
		const auto Centre = Wobble(InShape, InTilePoint);
		constexpr double HalfSamplingSquareInSamples = 0.25;
		const auto Offset = HalfSamplingSquareInSamples / InSubdivisions;
		constexpr int32 SharpFieldSampleCount = 4;
		const FVector2D Offsets[SharpFieldSampleCount] = {
			FVector2D(-Offset, -Offset), FVector2D(Offset, -Offset),
			FVector2D(-Offset, Offset), FVector2D(Offset, Offset)
		};
		OutLevel = 0.0;
		OutRamp = 0.0;
		for (const auto& Each : Offsets)
		{
			double Level, Ramp;
			PointFields(InGrid, InShape, Centre + Each, Level, Ramp);
			OutLevel += 0.25 * Level;
			OutRamp += 0.25 * Ramp;
		}
	}

	int32 GetSubdivisions(const FTileTerrainShape& InShape)
	{
		return FMath::Clamp(InShape.Subdivisions, 1, TileTerrain::MaxTerrainSubdivisions);
	}

	// The cell of samples a world point is in, and where in it.
	struct FSurfaceCell
	{
		FIntPoint Cell;
		double U = 0.0;
		double V = 0.0;

		FSurfaceCell(const FTileGridLayout& InLayout, int32 InSubdivisions, const FVector2D& InWorldXY)
		{
			const auto Samples = (InWorldXY - FVector2D(InLayout.Origin.X, InLayout.Origin.Y)) / InLayout.TileSize * InSubdivisions;
			Cell = FIntPoint(FMath::FloorToInt32(Samples.X), FMath::FloorToInt32(Samples.Y));
			U = Samples.X - Cell.X;
			V = Samples.Y - Cell.Y;
		}

		// The level there, on the two triangles of BuildChunk's cells: (0,0) (0,1) (1,0) and (1,0) (0,1) (1,1).
		double Interpolate(double InL00, double InL10, double InL01, double InL11) const
		{
			return U + V <= 1.0
				? InL00 + U * (InL10 - InL00) + V * (InL01 - InL00)
				: InL11 + (1.0 - U) * (InL01 - InL11) + (1.0 - V) * (InL10 - InL11);
		}
	};

	// Normalised Gaussian weights from -Radius to Radius, in samples.
	TArray<double> MakeKernel(const FTileTerrainShape& InShape)
	{
		constexpr double MinBlurSigmaSamples = 1e-3;
		constexpr double KernelRadiusInSigmas = 3.0;
		const auto Sigma = static_cast<double>(InShape.Softness) * GetSubdivisions(InShape);
		if (Sigma < MinBlurSigmaSamples) return { 1.0 };

		const int32 Radius = FMath::CeilToInt32(KernelRadiusInSigmas * Sigma);
		TArray<double> Weights;
		Weights.SetNum(2 * Radius + 1);
		auto Sum = 0.0;
		for (int32 Offset = -Radius; Offset <= Radius; ++Offset)
		{
			const auto Weight = FMath::Exp(-static_cast<double>(Offset * Offset) / (2.0 * Sigma * Sigma));
			Weights[Offset + Radius] = Weight;
			Sum += Weight;
		}
		for (auto& Weight : Weights) Weight /= Sum;
		return Weights;
	}

	// Step 4 for one level: how much of a level a point gets from the blurred share of ground at or
	// above it, pulled back to 0 or 1 except around the half-way line, where it rolls over.
	double RoundShare(double InShare, double InRoundness)
	{
		// Fully covered or fully clear stays exactly 1 or 0, whatever rounding the blur's sum left.
		constexpr double ShareRoundingTolerance = 1e-9;
		if (InShare >= 1.0 - ShareRoundingTolerance) return 1.0;
		if (InShare <= ShareRoundingTolerance) return 0.0;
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
				auto Sum = 0.0;
				for (int32 K = 0; K < InKernel.Num(); ++K) Sum += InKernel[K] * InWindow[(X + K) + Y * InWindowSize.X];
				Rows[X + Y * InOutSize.X] = Sum;
			}
		}

		OutValues.SetNumUninitialized(InOutSize.X * InOutSize.Y);
		for (int32 Y = 0; Y < InOutSize.Y; ++Y)
		{
			for (int32 X = 0; X < InOutSize.X; ++X)
			{
				auto Sum = 0.0;
				for (int32 K = 0; K < InKernel.Num(); ++K) Sum += InKernel[K] * Rows[X + (Y + K) * InOutSize.X];
				OutValues[X + Y * InOutSize.X] = Sum;
			}
		}
	}

	// The level of the water nearest a point (in tiles) if a water tile is within WaterReach of it.
	TOptional<int32> FindWaterLevel(const FTileGrid& InGrid, const FVector2D& InTilePoint)
	{
		const auto Centre = FIntPoint(FMath::FloorToInt32(InTilePoint.X), FMath::FloorToInt32(InTilePoint.Y));
		const int32 Reach = FMath::CeilToInt32(WaterReach);
		constexpr double WaterDistanceToleranceTiles = 1e-9;
		auto Best = WaterReach + WaterDistanceToleranceTiles;
		TOptional<int32> Level;
		for (int32 DY = -Reach - 1; DY <= Reach; ++DY)
		{
			for (int32 DX = -Reach - 1; DX <= Reach; ++DX)
			{
				const auto Tile = Centre + FIntPoint(DX, DY);
				const auto* Data = InGrid.FindTile(Tile);
				if (!Data || !Data->IsWater()) continue;

				const auto OutX = FMath::Max3(Tile.X - InTilePoint.X, 0.0, InTilePoint.X - (Tile.X + 1));
				const auto OutY = FMath::Max3(Tile.Y - InTilePoint.Y, 0.0, InTilePoint.Y - (Tile.Y + 1));
				const auto Distance = FMath::Sqrt(OutX * OutX + OutY * OutY);
				// The nearest water; on a tie (a point on both), the lower one, the same from every side.
				if (!(Distance < Best - WaterDistanceToleranceTiles)
					&& !(Distance < Best + WaterDistanceToleranceTiles && Level.IsSet()
						&& Data->Height < Level.GetValue()))
				{
					continue;
				}

				Best = Distance;
				Level = Data->Height;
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

	constexpr int32 ColorKeysPerTileType = 2;
	constexpr int32 MaxAdjacentColorKeys = 4;

	int32 MakeColorKey(const FTileData& InTile)
	{
		return static_cast<int32>(InTile.Type) * ColorKeysPerTileType + (InTile.IsWet() ? 1 : 0);
	}

	// The types around a (wobbled) point and their weights, which add up to 1. Each of the four tiles
	// whose centres surround the point weighs from 1 at its own centre to 0 at its neighbours', along a
	// smoothstep each way. So a tile's middle is always its own type, a lone tile reads as a rounded
	// square, a diagonal stair of tiles as one gently waving border, and the inside corner of an L as a curve.
	int32 GatherColorKeys(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InTilePoint,
		FColorKey (&OutKeys)[MaxAdjacentColorKeys])
	{
		const auto Point = Wobble(InShape, InTilePoint) - FVector2D(0.5, 0.5);
		const auto Size = InGrid.GetSize();
		const int32 X0 = FMath::FloorToInt32(Point.X);
		const int32 Y0 = FMath::FloorToInt32(Point.Y);
		const auto FX = FMath::SmoothStep(0.0, 1.0, Point.X - X0);
		const auto FY = FMath::SmoothStep(0.0, 1.0, Point.Y - Y0);

		int32 Num = 0;
		for (int32 DY = 0; DY <= 1; ++DY)
		{
			for (int32 DX = 0; DX <= 1; ++DX)
			{
				const auto Weight = (DX ? FX : 1.0 - FX) * (DY ? FY : 1.0 - FY);
				if (Weight <= 0.0) continue;
				const auto Tile = FIntPoint(FMath::Clamp(X0 + DX, 0, Size.X - 1), FMath::Clamp(Y0 + DY, 0, Size.Y - 1));
				const auto& Data = InGrid.GetTile(Tile);
				if (!Data.IsGenerated()) continue;

				const int32 Key = MakeColorKey(Data);
				int32 Index = 0;
				while (Index < Num && OutKeys[Index].Key != Key) ++Index;
				if (Index == Num) OutKeys[Num++] = FColorKey{ Key };
				auto& Entry = OutKeys[Index];
				Entry.Weight += Weight;
				if (!(Weight > Entry.TileWeight)) continue;

				Entry.TileWeight = Weight;
				Entry.Tile = Tile;
			}
		}
		return Num;
	}

	// The heaviest of the gathered types; the first one on a tie.
	int32 FindHeaviest(const FColorKey (&InKeys)[MaxAdjacentColorKeys], int32 InNum)
	{
		constexpr double ColorWeightTieTolerance = 1e-12;
		int32 Best = 0;
		for (int32 Index = 1; Index < InNum; ++Index)
		{
			if (InKeys[Index].Weight > InKeys[Best].Weight + ColorWeightTieTolerance) Best = Index;
		}
		return Best;
	}

	FLinearColor GetKeyColor(const FTileTerrainPalette& InPalette, int32 InKey)
	{
		const int32 Type = InKey / ColorKeysPerTileType;
		if (Type == static_cast<int32>(ETileType::Water)) return InPalette.WaterBed;
		if (Type < 0 || Type >= UE_ARRAY_COUNT(InPalette.Types)) return InPalette.Cliff;
		return (InKey & 1) ? InPalette.WateredTypes[Type] : InPalette.Types[Type];
	}

	// The ground's colour at a point in tiles: the types' colours, weighted by their weights raised to
	// 1 / ColorSoftness, so the heaviest type takes over quickly on either side of a border while the
	// border itself is a short blend instead of the mesh's stair steps.
	FLinearColor GetGroundColor(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette, const FVector2D& InTilePoint)
	{
		FColorKey Keys[MaxAdjacentColorKeys];
		const int32 Num = GatherColorKeys(InGrid, InShape, InTilePoint, Keys);
		if (Num == 0) return InPalette.Cliff;

		const auto Softness = FMath::Clamp(static_cast<double>(InShape.ColorSoftness), 0.0, 1.0);
		constexpr double HardColorEdgeMaxSoftness = 1e-3;
		if (Num == 1 || Softness <= HardColorEdgeMaxSoftness)
		{
			return GetKeyColor(InPalette, Keys[FindHeaviest(Keys, Num)].Key);
		}

		const auto Power = 1.0 / Softness;
		auto Sum = FLinearColor::Transparent;
		auto Total = 0.0;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const auto Weight = FMath::Pow(Keys[Index].Weight, Power);
			Sum += GetKeyColor(InPalette, Keys[Index].Key) * static_cast<float>(Weight);
			Total += Weight;
		}
		return Total > 0.0 ? Sum / static_cast<float>(Total) : GetKeyColor(InPalette, Keys[FindHeaviest(Keys, Num)].Key);
	}

	// Light the mountain by its broad slope. Using the local normal alone paints
	// a horizontal cliff stripe on every metre of an otherwise continuous hillside.
	FVector MountainNormal(const FTileGrid& Grid, const FVector2D& Point, const FVector& Normal, double Level)
	{
		constexpr int32 GradientReachTiles = 3;
		constexpr double GradientSpanTiles = 2.0 * GradientReachTiles;
		constexpr int32 MountainNormalGridStepTiles = 4;
		constexpr double MountainNormalSampleSpacingTiles = static_cast<double>(MountainNormalGridStepTiles);
		constexpr double BroadNormalMaxWeight = 0.93;
		constexpr double BroadNormalStartLevel = 3.0;
		constexpr double BroadNormalFullLevel = 6.0;

		const auto& Layout = Grid.GetLayout();
		const auto At = [&](int32 X, int32 Y)
		{
			const auto Tile = FIntPoint(FMath::Clamp(X, 0, Layout.Size.X - 1), FMath::Clamp(Y, 0, Layout.Size.Y - 1));
			const auto& Data = Grid.GetTile(Tile);
			return Data.Height + (Data.IsSlope() ? 0.5 : 0.0);
		};
		const auto Gradient = [&](int32 X, int32 Y)
		{
			return FVector(At(X - GradientReachTiles, Y) - At(X + GradientReachTiles, Y),
				At(X, Y - GradientReachTiles) - At(X, Y + GradientReachTiles),
				GradientSpanTiles * Layout.TileSize / Layout.LevelHeight);
		};
		const int32 X = FMath::FloorToInt32(Point.X / MountainNormalSampleSpacingTiles) * MountainNormalGridStepTiles;
		const int32 Y = FMath::FloorToInt32(Point.Y / MountainNormalSampleSpacingTiles) * MountainNormalGridStepTiles;
		const auto U = (Point.X - X) / MountainNormalSampleSpacingTiles;
		const auto V = (Point.Y - Y) / MountainNormalSampleSpacingTiles;
		const auto North = FMath::Lerp(Gradient(X, Y), Gradient(X + MountainNormalGridStepTiles, Y), U);
		const auto South = FMath::Lerp(Gradient(X, Y + MountainNormalGridStepTiles),
			Gradient(X + MountainNormalGridStepTiles, Y + MountainNormalGridStepTiles), U);
		const auto Broad = FMath::Lerp(North, South, V).GetSafeNormal();
		const auto Blend = BroadNormalMaxWeight * FMath::SmoothStep(BroadNormalStartLevel, BroadNormalFullLevel, Level);
		return FMath::Lerp(Normal, Broad, Blend).GetSafeNormal();
	}

	// Adds a quad A B C D (in order around it) facing InFacing.
	void AddQuad(TArray<int32>& OutTriangles, int32 InA, int32 InB, int32 InC, int32 InD, const TArray<FVector>& InPositions, const FVector& InFacing)
	{
		// UE's front face: (P1 - P2) x (P0 - P2) points out of it.
		const auto& A = InPositions[InA];
		const auto& B = InPositions[InB];
		const auto& C = InPositions[InC];
		const auto bFlip = FVector::DotProduct((B - C) ^ (A - C), InFacing) < 0.0;
		if (!bFlip)
		{
			OutTriangles.Append({ InA, InB, InC, InA, InC, InD });
		}
		else
		{
			OutTriangles.Append({ InA, InC, InB, InA, InD, InC });
		}
	}
}

TOptional<int32> TileTerrain::WaterLevelAt(const FTileGrid& InGrid, const FVector2D& InPoint)
{
	return TileTerrainPrivate::FindWaterLevel(InGrid, InPoint);
}

float TileTerrain::SnowCover(const FVector2D& InPoint, double InLevel, double InNormalZ)
{
	constexpr double SnowDriftBiasLevels = 6.0;
	constexpr double BroadDriftAmplitudeLevels = 8.0;
	constexpr double BroadDriftFrequencyPerTile = 0.045;
	constexpr double FineDriftAmplitudeLevels = 4.0;
	constexpr double FineDriftFrequencyPerTile = 0.17;
	constexpr double SteepSnowLineRiseLevels = 10.0;
	constexpr double SnowFadeLevels = 2.0;
	constexpr double SnowStartNormalZ = 0.28;
	constexpr double SnowFullNormalZ = 0.66;

	if (InLevel <= RegionRules::SnowLine) return 0.f;
	const auto Drift = SnowDriftBiasLevels
		+ BroadDriftAmplitudeLevels * FMath::PerlinNoise2D(InPoint * BroadDriftFrequencyPerTile)
		+ FineDriftAmplitudeLevels * FMath::PerlinNoise2D(InPoint * FineDriftFrequencyPerTile);
	const auto Limit = RegionRules::SnowLine + FMath::Max(0.0, Drift) + SteepSnowLineRiseLevels * (1.0 - InNormalZ);
	return static_cast<float>(FMath::SmoothStep(Limit, Limit + SnowFadeLevels, InLevel)
		* FMath::SmoothStep(SnowStartNormalZ, SnowFullNormalZ, InNormalZ));
}

FLinearColor TileTerrain::MountainColor(const FTileTerrainPalette& InPalette, const FLinearColor& InGround,
	const FVector2D& InPoint, double InLevel, double InNormalZ)
{
	constexpr double RockBlendStartNormalZ = 0.38;
	constexpr double RockBlendFullNormalZ = 0.94;
	constexpr FLinearColor MountainFaceTint(0.32f, 0.43f, 0.61f);

	const auto& Rock = InPalette.Types[static_cast<int32>(ETileType::Rock)];
	const auto Exposure = static_cast<float>(FMath::SmoothStep(RockBlendStartNormalZ, RockBlendFullNormalZ, InNormalZ));
	const auto Face = FMath::Lerp(InPalette.Cliff, Rock, Exposure) * MountainFaceTint;
	if (InLevel <= RegionRules::TreeLine)
	{
		// Darken the grass under the pine belt, which remains visible past the last streamed tree.
		constexpr FLinearColor PineBeltTint(0.18f, 0.36f, 0.49f);
		constexpr double PineCoverStartLevel = 3.0;
		constexpr double PineCoverFullLevel = 8.0;
		constexpr double PineTintMaxWeight = 0.92;
		constexpr double TreeLineFadeLevels = 8.0;
		constexpr double TreeLineNoiseAmplitudeLevels = 6.0;
		constexpr double TreeLineNoiseFrequencyPerTile = 0.06;
		constexpr double BareRockFullNormalZ = 0.48;
		constexpr double BareRockFadeEndNormalZ = 0.83;

		const auto& Grass = InPalette.Types[static_cast<int32>(ETileType::Grass)];
		const auto Pines = Grass * PineBeltTint;
		const auto Cover = FMath::SmoothStep(PineCoverStartLevel, PineCoverFullLevel, InLevel);
		const auto Forest = FMath::Lerp(InGround, Pines, static_cast<float>(Cover * PineTintMaxWeight));
		const auto Edge = RegionRules::TreeLine - TreeLineFadeLevels
			+ TreeLineNoiseAmplitudeLevels * FMath::PerlinNoise2D(InPoint * TreeLineNoiseFrequencyPerTile);
		const auto Bare = FMath::Max(FMath::SmoothStep(Edge, static_cast<double>(RegionRules::TreeLine), InLevel),
			Cover * (1.0 - FMath::SmoothStep(BareRockFullNormalZ, BareRockFadeEndNormalZ, InNormalZ)));
		return FMath::Lerp(Forest, Face, static_cast<float>(Bare));
	}
	return FMath::Lerp(Face, FLinearColor::White, SnowCover(InPoint, InLevel, InNormalZ));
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

	FColorKey Keys[MaxAdjacentColorKeys];
	const int32 Num = GatherColorKeys(InGrid, InShape, InTilePoint, Keys);
	if (Num > 0) return Keys[FindHeaviest(Keys, Num)].Tile;

	double U, V;
	return ClampedTile(InGrid, Wobble(InShape, InTilePoint), U, V);
}

void TileTerrain::ComputeLevels(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntPoint& InMin, const FIntPoint& InMax, TArray<double>& OutLevels)
{
	using namespace TileTerrainPrivate;

	const int32 Subdivisions = GetSubdivisions(InShape);
	const auto Kernel = MakeKernel(InShape);
	const int32 Radius = Kernel.Num() / 2;
	const auto OutSize = FIntPoint(InMax.X - InMin.X + 1, InMax.Y - InMin.Y + 1);
	OutLevels.Reset();
	if (OutSize.X <= 0 || OutSize.Y <= 0 || InGrid.GetLayout().IsEmpty()) return;

	// Sharp fields over the window plus the kernel's reach.
	const auto WindowMin = InMin - FIntPoint(Radius, Radius);
	const auto WindowSize = OutSize + FIntPoint(2 * Radius, 2 * Radius);
	TArray<double> SharpLevels, SharpRamps;
	SharpLevels.SetNumUninitialized(WindowSize.X * WindowSize.Y);
	SharpRamps.SetNumUninitialized(WindowSize.X * WindowSize.Y);
	for (int32 Y = 0; Y < WindowSize.Y; ++Y)
	{
		for (int32 X = 0; X < WindowSize.X; ++X)
		{
			const auto Point = FVector2D(static_cast<double>(WindowMin.X + X) / Subdivisions, static_cast<double>(WindowMin.Y + Y) / Subdivisions);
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
	auto MinLevel = TNumericLimits<double>::Max();
	auto MaxLevel = TNumericLimits<double>::Lowest();
	for (const auto Level : SharpLevels)
	{
		MinLevel = FMath::Min(MinLevel, Level);
		MaxLevel = FMath::Max(MaxLevel, Level);
	}
	const int32 Lowest = FMath::FloorToInt32(MinLevel);
	// The ordinary pipeline tops out at 8 + 16. Above the tree line the bare rock
	// keeps the continuous blurred profile. Don't convolve once per metre of a peak.
	const int32 Highest = FMath::Min(FMath::CeilToInt32(MaxLevel), RegionRules::TreeLine);
	if (Lowest >= RegionRules::TreeLine)
	{
		OutLevels = MoveTemp(Blurred);
		return;
	}

	// The first sum is the lowest whole level: a level at or below the window's lowest ground covers
	// every sample (its rounded share is exactly 1), so any window that reaches lower adds the same.
	OutLevels.Init(static_cast<double>(Lowest), OutSize.X * OutSize.Y);
	constexpr double MaxBankRoundness = 0.5;
	const auto Roundness = FMath::Clamp(static_cast<double>(InShape.BankRoundness), 0.0, MaxBankRoundness);
	TArray<double> Above, AboveBlurred;
	Above.SetNumUninitialized(SharpLevels.Num());
	for (int32 Level = Lowest + 1; Level <= Highest; ++Level)
	{
		for (int32 Index = 0; Index < SharpLevels.Num(); ++Index)
		{
			Above[Index] = FMath::Clamp(SharpLevels[Index] - (Level - 1), 0.0, 1.0);
		}
		Blur(Kernel, Above, WindowSize, OutSize, AboveBlurred);
		for (int32 Index = 0; Index < OutLevels.Num(); ++Index)
		{
			OutLevels[Index] += RoundShare(AboveBlurred[Index], Roundness);
		}
	}

	// Fade out the last shelves as the slope reaches bare rock. Reuse the ramp field
	// so both ramps and alpine faces keep the plain blurred height.
	constexpr int32 AlpineShelfFadeLevels = 4;
	constexpr double AlpineShelfFadeRangeLevels = static_cast<double>(AlpineShelfFadeLevels);
	if (MaxLevel > RegionRules::TreeLine - AlpineShelfFadeLevels)
	{
		const double Line = RegionRules::TreeLine;
		for (int32 Index = 0; Index < Ramps.Num(); ++Index)
		{
			const auto Bare = FMath::SmoothStep(Line - AlpineShelfFadeRangeLevels, Line, Blurred[Index]);
			Ramps[Index] = FMath::Max(Ramps[Index], Bare / RampKeep);
		}
	}
	for (int32 Index = 0; Index < OutLevels.Num(); ++Index)
	{
		const auto Blend = FMath::Clamp(Ramps[Index] * RampKeep, 0.0, 1.0);
		OutLevels[Index] = FMath::Lerp(OutLevels[Index], Blurred[Index], Blend);
	}
}

double TileTerrain::GetSurfaceZ(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FVector2D& InWorldXY)
{
	using namespace TileTerrainPrivate;

	const auto& Layout = InGrid.GetLayout();
	const FSurfaceCell At(Layout, GetSubdivisions(InShape), InWorldXY);
	TArray<double> Levels;
	ComputeLevels(InGrid, InShape, At.Cell, At.Cell + FIntPoint(1, 1), Levels);
	constexpr int32 SurfaceCellCornerCount = 4;
	if (Levels.Num() != SurfaceCellCornerCount) return Layout.Origin.Z;
	return Layout.Origin.Z + At.Interpolate(Levels[0], Levels[1], Levels[2], Levels[3]) * Layout.LevelHeight;
}

TileTerrain::FSurfacePatch::FSurfacePatch(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FIntRect& InTiles)
	: Layout(InGrid.GetLayout())
	, Tiles(InTiles)
	, Subdivisions(TileTerrainPrivate::GetSubdivisions(InShape))
{
	ComputeLevels(InGrid, InShape, Tiles.Min * Subdivisions, Tiles.Max * Subdivisions, Levels);
}

double TileTerrain::FSurfacePatch::GetZ(const FVector2D& InWorldXY) const
{
	const TileTerrainPrivate::FSurfaceCell At(Layout, Subdivisions, InWorldXY);
	const auto First = At.Cell - Tiles.Min * Subdivisions;
	const auto Cells = Tiles.Size() * Subdivisions;
	if (!ensure(First.X >= 0 && First.Y >= 0 && First.X < Cells.X && First.Y < Cells.Y)) return Layout.Origin.Z;

	const int32 Row = Cells.X + 1;
	const int32 Index = First.X + First.Y * Row;
	if (!Levels.IsValidIndex(Index + Row + 1)) return Layout.Origin.Z;
	return Layout.Origin.Z + At.Interpolate(Levels[Index], Levels[Index + 1], Levels[Index + Row], Levels[Index + Row + 1]) * Layout.LevelHeight;
}

int32 TileTerrain::GetChunkMargin(const FTileTerrainShape& InShape, float InWaterBankMaxDistance)
{
	// MountainNormal compares tiles 3 past a lattice of 4.
	constexpr int32 MountainReach = 8;
	// The blur, the wobble, and whole steps for the normals' extra sample, rounding and a flaring ramp.
	const int32 HeightReach = FMath::CeilToInt32(3.f * InShape.Softness + InShape.EdgeWobble) + 5;
	const int32 BankReach = FMath::CeilToInt32(FMath::Max(0.f, InWaterBankMaxDistance)) + 2;
	return FMath::Max3(MountainReach, HeightReach, BankReach);
}

void TileTerrain::BuildChunk(const FTileGrid& InGrid, const FTileTerrainShape& InShape, const FTileTerrainPalette& InPalette,
	const FIntPoint& InFirst, const FIntPoint& InEnd, FTileTerrainMesh& OutGround, FTileTerrainMesh& OutWater, float InWaterBankMaxDistance)
{
	using namespace TileTerrainPrivate;

	OutGround = FTileTerrainMesh();
	OutWater = FTileTerrainMesh();
	const auto& Layout = InGrid.GetLayout();
	if (Layout.IsEmpty() || InEnd.X <= InFirst.X || InEnd.Y <= InFirst.Y) return;

	const int32 Subdivisions = GetSubdivisions(InShape);
	const double Spacing = Layout.TileSize / Subdivisions;

	// Levels of every sample the chunk's vertices use, plus one more around them for the normals.
	const auto Min = InFirst * Subdivisions - FIntPoint(1, 1);
	const auto Max = InEnd * Subdivisions + FIntPoint(1, 1);
	const int32 Stride = Max.X - Min.X + 1;
	TArray<double> Levels;
	ComputeLevels(InGrid, InShape, Min, Max, Levels);
	const auto Level = [&](int32 InX, int32 InY) { return Levels[(InX - Min.X) + (InY - Min.Y) * Stride]; };

	const auto Position = [&](int32 InX, int32 InY)
	{
		return FVector(Layout.Origin.X + InX * Spacing, Layout.Origin.Y + InY * Spacing, Layout.Origin.Z + Level(InX, InY) * Layout.LevelHeight);
	};

	// Normals and colours per sample, shared by the tiles that meet there.
	const auto First = InFirst * Subdivisions;
	const auto Count = (InEnd - InFirst) * Subdivisions + FIntPoint(1, 1);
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
			const auto SlopeX = (Level(X + 1, Y) - Level(X - 1, Y)) * Layout.LevelHeight / (2.0 * Spacing);
			const auto SlopeY = (Level(X, Y + 1) - Level(X, Y - 1)) * Layout.LevelHeight / (2.0 * Spacing);
			auto Normal = FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal();
			const auto Point = FVector2D(X, Y) / Subdivisions;
			const auto bMountain = InPalette.bRegions && Level(X, Y) > static_cast<double>(MountainColorStartLevel);
			if (bMountain) Normal = MountainNormal(InGrid, Point, Normal, Level(X, Y));
			SampleNormals[SampleIndex(X, Y)] = Normal;
			const auto Color = GetGroundColor(InGrid, InShape, InPalette, Point);

			// Up-facing Z falls from 1 as the ground steepens; cos of the angle, so Start is the larger value.
			const auto Steep = CliffStart > CliffEnd
				? static_cast<float>(FMath::SmoothStep(0.0, 1.0, (CliffStart - Normal.Z) / (CliffStart - CliffEnd)))
				: (Normal.Z < CliffStart ? 1.f : 0.f);

			const auto Ground = FMath::Lerp(Color, InPalette.Cliff, Steep);
			SampleColors[SampleIndex(X, Y)] = bMountain
				? MountainColor(InPalette, Ground, Point, Level(X, Y), Normal.Z) : Ground;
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
	OutGround.Triangles.Reserve(NumTiles * Subdivisions * Subdivisions * IndicesPerTerrainQuad);

	for (int32 TileY = InFirst.Y; TileY < InEnd.Y; ++TileY)
	{
		for (int32 TileX = InFirst.X; TileX < InEnd.X; ++TileX)
		{
			const auto Tile = FIntPoint(TileX, TileY);
			float Puddles[TilePuddles::NumCustomDataFloats] = { 0.f, 0.f };
			if (TilePuddles::CanHoldWater(InGrid.GetTile(Tile))) TilePuddles::MakeCustomData(InGrid, Tile, Puddles);
			const auto PuddleUV = FVector2D(Puddles[0], Puddles[1]);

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
	constexpr double SkirtDepthBelowOriginLevels = 0.5;
	const auto BottomZ = Layout.Origin.Z - SkirtDepthBelowOriginLevels * Layout.LevelHeight;
	constexpr int32 SkirtVerticesPerSample = 2;
	const auto AddSkirt = [&](const FIntPoint& InStart, const FIntPoint& InStep, int32 InCount, const FVector& InOutward)
	{
		const int32 Base = OutGround.Positions.Num();
		for (int32 Step = 0; Step <= InCount; ++Step)
		{
			const auto Sample = InStart + InStep * Step;
			const auto Top = Position(Sample.X, Sample.Y);
			for (const auto& Vertex : { Top, FVector(Top.X, Top.Y, FMath::Min(BottomZ, Top.Z)) })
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
			const int32 Top0 = Base + Step * SkirtVerticesPerSample;
			AddQuad(OutGround.Triangles, Top0, Top0 + 2, Top0 + 3, Top0 + 1, OutGround.Positions, InOutward);
		}
	};

	const auto Size = Layout.Size;
	if (InFirst.Y == 0)    AddSkirt(First, FIntPoint(1, 0), Count.X - 1, FVector(0, -1, 0));
	if (InEnd.Y == Size.Y)
	{
		AddSkirt(FIntPoint(First.X, InEnd.Y * Subdivisions), FIntPoint(1, 0), Count.X - 1, FVector(0, 1, 0));
	}
	if (InFirst.X == 0)    AddSkirt(First, FIntPoint(0, 1), Count.Y - 1, FVector(-1, 0, 0));
	if (InEnd.X == Size.X)
	{
		AddSkirt(FIntPoint(InEnd.X * Subdivisions, First.Y), FIntPoint(0, 1), Count.Y - 1, FVector(1, 0, 0));
	}

	for (const auto& Vertex : OutGround.Positions) OutGround.Bounds += Vertex;

	// The water: a flat sheet per body of water on the same samples, wherever water is near, kept only
	// in cells where the ground dips below it.
	TArray<TOptional<int32>> WaterLevels;
	WaterLevels.SetNum(Count.X * Count.Y);
	auto bAnyWater = false;
	for (int32 Y = First.Y; Y < First.Y + Count.Y; ++Y)
	{
		for (int32 X = First.X; X < First.X + Count.X; ++X)
		{
			auto& WaterLevel = WaterLevels[SampleIndex(X, Y)];
			WaterLevel = FindWaterLevel(InGrid, FVector2D(static_cast<double>(X) / Subdivisions, static_cast<double>(Y) / Subdivisions));
			bAnyWater |= WaterLevel.IsSet();
		}
	}
	if (!bAnyWater) return;

	const auto Banks = FTileWaterBankField::Compute(InGrid, InFirst, InEnd, InWaterBankMaxDistance);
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
		const auto Corner = FIntPoint(FMath::FloorToInt32(static_cast<double>(InX) / Subdivisions), FMath::FloorToInt32(static_cast<double>(InY) / Subdivisions));
		const auto U = static_cast<double>(InX) / Subdivisions - Corner.X;
		const auto V = static_cast<double>(InY) / Subdivisions - Corner.Y;
		const auto Bank = [&](int32 InDX, int32 InDY) { return static_cast<double>(Banks.GetCornerDistance(Corner + FIntPoint(InDX, InDY))); };
		const auto BankDistance = FMath::Lerp(FMath::Lerp(Bank(0, 0), Bank(1, 0), U), FMath::Lerp(Bank(0, 1), Bank(1, 1), U), V);

		const auto SurfaceLevel = static_cast<double>(WaterLevels[SampleIndex(InX, InY)].GetValue()) - InShape.WaterSurfaceDrop;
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
			const auto& W00 = WaterLevels[SampleIndex(X, Y)];
			const auto& W10 = WaterLevels[SampleIndex(X + 1, Y)];
			const auto& W01 = WaterLevels[SampleIndex(X, Y + 1)];
			const auto& W11 = WaterLevels[SampleIndex(X + 1, Y + 1)];
			if (!W00.IsSet() || !W10.IsSet() || !W01.IsSet() || !W11.IsSet()) continue;
			if (W00.GetValue() != W10.GetValue() || W00.GetValue() != W01.GetValue()
				|| W00.GetValue() != W11.GetValue())
			{
				continue;
			}
			if (FMath::Max(FMath::Max(Depth(X, Y), Depth(X + 1, Y)),
				FMath::Max(Depth(X, Y + 1), Depth(X + 1, Y + 1))) <= 0.0)
			{
				continue;
			}

			const int32 I00 = AddWaterVertex(X, Y);
			const int32 I10 = AddWaterVertex(X + 1, Y);
			const int32 I01 = AddWaterVertex(X, Y + 1);
			const int32 I11 = AddWaterVertex(X + 1, Y + 1);
			OutWater.Triangles.Append({ I00, I01, I10, I10, I01, I11 });
		}
	}
	for (const auto& Vertex : OutWater.Positions) OutWater.Bounds += Vertex;
}
