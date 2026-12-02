#include "WorldFillRules.h"

#include "DecorationSet.h"
#include "TileGrid.h"
#include "TileGridLayout.h"

#include "Misc/Crc.h"


namespace WorldFillRulesPrivate
{
	// Instances keep this far (in tiles) from the tile's edges, so a tuft never pokes into the next tile.
	constexpr double EdgeMargin = 0.1;

	// Stable across sessions and machines, unlike an FName's hash.
	uint32 LayerSalt(const FDecorationLayer& InLayer)
	{
		return FCrc::StrCrc32(*InLayer.Id.ToString());
	}

	uint32 HashTile(uint32 InSalt, const FIntPoint& InTile)
	{
		return MurmurFinalize32(HashCombineFast(InSalt, HashCombineFast(static_cast<uint32>(InTile.X), static_cast<uint32>(InTile.Y))));
	}

	// 1 on average over the map; with full clumping 0 in the gaps and up to 2 in the patches.
	float ClumpFactor(const FDecorationLayer& InLayer, uint32 InSalt, const FIntPoint& InTile)
	{
		if (InLayer.Clumping <= 0.f) return 1.f;

		// Each layer reads the noise at its own offset, so grass and flowers do not share their gaps.
		const FVector2D Offset(static_cast<double>(InSalt % 1009) * 3.17, static_cast<double>((InSalt / 1009) % 1013) * 2.71);
		const FVector2D Point = (FVector2D(InTile) + FVector2D(0.5)) * InLayer.ClumpScale + Offset;
		const float Noise = FMath::Clamp(FMath::PerlinNoise2D(Point) * 0.5f + 0.5f, 0.f, 1.f);
		const float Patch = 2.f * FMath::SmoothStep(0.3f, 0.7f, Noise);
		return FMath::Lerp(1.f, Patch, InLayer.Clumping);
	}
}


int32 WorldFillRules::NeighbourDistance(const FTileGrid& InGrid, const FIntPoint& InTile, TFunctionRef<bool(const FTileData&)> InIsTarget)
{
	const FTileData* Self = InGrid.FindTile(InTile);
	if (Self && InIsTarget(*Self)) return 0;

	for (int32 Ring = 1; Ring <= MaxNeighbourDistance; ++Ring)
	{
		for (int32 DY = -Ring; DY <= Ring; ++DY)
		{
			// Whole rows at the top and bottom of the ring, only the two ends in between.
			const bool bEdgeRow = FMath::Abs(DY) == Ring;
			const int32 Step = bEdgeRow ? 1 : 2 * Ring;
			for (int32 DX = -Ring; DX <= Ring; DX += Step)
			{
				const FTileData* Tile = InGrid.FindTile(InTile + FIntPoint(DX, DY));
				if (Tile && Tile->IsGenerated() && InIsTarget(*Tile)) return Ring;
			}
		}
	}
	return FarDistance;
}

WorldFillRules::FTileSample WorldFillRules::SampleTile(const FTileGrid& InGrid, const FIntPoint& InTile)
{
	FTileSample Sample;
	Sample.Tile = InTile;
	if (const FTileData* Tile = InGrid.FindTile(InTile)) Sample.Data = *Tile;
	Sample.WaterDistance = NeighbourDistance(InGrid, InTile, [](const FTileData& Tile) { return Tile.IsWater(); });
	Sample.RoadDistance = NeighbourDistance(InGrid, InTile, [](const FTileData& Tile) { return Tile.Type == ETileType::Road; });
	return Sample;
}

FIntRect WorldFillRules::TilesInBox(const FTileGridLayout& InLayout, const FBox& InBox)
{
	if (InLayout.IsEmpty() || !InBox.IsValid) return FIntRect();

	// Tile X's centre is Origin + (X + 0.5) * TileSize; the first tile at or past Min, the first past Max.
	const auto FirstAtOrAfter = [&InLayout](double InWorld, double InOrigin)
	{
		return FMath::CeilToInt32((InWorld - InOrigin) / InLayout.TileSize - 0.5);
	};
	FIntRect Rect(
		FirstAtOrAfter(InBox.Min.X, InLayout.Origin.X), FirstAtOrAfter(InBox.Min.Y, InLayout.Origin.Y),
		FirstAtOrAfter(InBox.Max.X, InLayout.Origin.X), FirstAtOrAfter(InBox.Max.Y, InLayout.Origin.Y));
	Rect.Min.X = FMath::Clamp(Rect.Min.X, 0, InLayout.Size.X);
	Rect.Min.Y = FMath::Clamp(Rect.Min.Y, 0, InLayout.Size.Y);
	Rect.Max.X = FMath::Clamp(Rect.Max.X, Rect.Min.X, InLayout.Size.X);
	Rect.Max.Y = FMath::Clamp(Rect.Max.Y, Rect.Min.Y, InLayout.Size.Y);
	return Rect;
}

double WorldFillRules::SurfaceLevels(const FTileData& InTile, double InU, double InV)
{
	if (!InTile.IsSlope()) return 0.0;

	const auto Corner = [&InTile](ETileCorner InCorner) { return InTile.HasRaisedCorner(InCorner) ? 1.0 : 0.0; };
	const double North = FMath::Lerp(Corner(ETileCorner::NorthWest), Corner(ETileCorner::NorthEast), InU);
	const double South = FMath::Lerp(Corner(ETileCorner::SouthWest), Corner(ETileCorner::SouthEast), InU);
	return FMath::Lerp(North, South, InV);
}

FVector WorldFillRules::SurfacePoint(const FTileGridLayout& InLayout, const FIntPoint& InTile, const FTileData& InData, double InU, double InV)
{
	return FVector(
		InLayout.Origin.X + (static_cast<double>(InTile.X) + InU) * InLayout.TileSize,
		InLayout.Origin.Y + (static_cast<double>(InTile.Y) + InV) * InLayout.TileSize,
		InLayout.LevelToZ(InData.Height) + SurfaceLevels(InData, InU, InV) * InLayout.LevelHeight);
}

bool WorldFillRules::CanGrow(const FDecorationLayer& InLayer, const FTileSample& InSample)
{
	const FTileData& Tile = InSample.Data;
	if (!Tile.IsGenerated() || Tile.IsWater()) return false;
	if (!InLayer.AllowedTiles.Contains(Tile.Type)) return false;
	if (Tile.IsSlope() && !InLayer.bAllowSlopes) return false;
	if (Tile.HasFlag(ETileFlags::Occupied) && !InLayer.bAllowOccupied) return false;
	if (Tile.Fertility < InLayer.MinFertility || Tile.Fertility > InLayer.MaxFertility) return false;
	if (Tile.Moisture < InLayer.MinMoisture || Tile.Moisture > InLayer.MaxMoisture) return false;
	if (InSample.WaterDistance < InLayer.MinWaterDistance) return false;
	if (InLayer.MaxWaterDistance > 0 && InSample.WaterDistance > InLayer.MaxWaterDistance) return false;
	if (InLayer.MaxRoadDistance > 0 && InSample.RoadDistance > InLayer.MaxRoadDistance) return false;
	return true;
}

void WorldFillRules::Scatter(TConstArrayView<FDecorationLayer> InLayers, const FTileGridLayout& InLayout, const FTileSample& InSample,
	TArray<FDecorationInstance>& OutInstances)
{
	using namespace WorldFillRulesPrivate;

	for (int32 LayerIndex = 0; LayerIndex < InLayers.Num(); ++LayerIndex)
	{
		const FDecorationLayer& Layer = InLayers[LayerIndex];
		if (Layer.Meshes.IsEmpty() || !CanGrow(Layer, InSample)) continue;

		const uint32 Salt = LayerSalt(Layer);
		const float Density = Layer.GetDensity(InSample.Data.Biome) * ClumpFactor(Layer, Salt, InSample.Tile);
		if (Density <= 0.f) continue;

		FRandomStream Stream(static_cast<int32>(HashTile(Salt, InSample.Tile)));
		const int32 Whole = FMath::FloorToInt32(Density);
		const int32 Count = Whole + (Stream.FRand() < Density - static_cast<float>(Whole) ? 1 : 0);

		const double MinScale = FMath::Min(Layer.ScaleRange.X, Layer.ScaleRange.Y);
		const double MaxScale = FMath::Max(Layer.ScaleRange.X, Layer.ScaleRange.Y);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double U = FMath::Lerp(EdgeMargin, 1.0 - EdgeMargin, static_cast<double>(Stream.FRand()));
			const double V = FMath::Lerp(EdgeMargin, 1.0 - EdgeMargin, static_cast<double>(Stream.FRand()));
			const float Yaw = Stream.FRandRange(0.f, 360.f);
			const double Scale = FMath::Lerp(MinScale, MaxScale, static_cast<double>(Stream.FRand()));

			FDecorationInstance& Instance = OutInstances.AddDefaulted_GetRef();
			Instance.Layer = LayerIndex;
			Instance.Mesh = Stream.RandHelper(Layer.Meshes.Num());
			Instance.Transform = FTransform(FRotator(0.f, Yaw, 0.f), SurfacePoint(InLayout, InSample.Tile, InSample.Data, U, V), FVector(Scale));
		}
	}
}
