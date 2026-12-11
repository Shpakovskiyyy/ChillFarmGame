#include "TileMoisture.h"

#include "TileGrid.h"
#include "TileData.h"
#include "TileFarmSites.h"

void TileMoisture::ComputeWaterDistance(const FTileGrid& InGrid, TArray<int32>& OutDistance)
{
	// The same multi-source flood fill the farm sites use: water tiles at 0, every other tile the
	// number of cardinal steps to the nearest water, INDEX_NONE when there is no water at all.
	TileFarmSites::ComputeDistanceField(InGrid, [](const FTileData& InTile) { return InTile.IsWater(); }, OutDistance);
}

float TileMoisture::BlendWithWater(float InNoise, int32 InDistance, float InWeight, int32 InRange)
{
	if (InWeight <= 0.f || InRange <= 0) return InNoise;

	// INDEX_NONE (no water anywhere) counts as far away: the water part is 0.
	const float WaterPart = InDistance == INDEX_NONE ? 0.f
		: 1.f - FMath::Min(FMath::Max(InDistance, 0) / static_cast<float>(InRange), 1.f);

	return (1.f - InWeight) * InNoise + InWeight * WaterPart;
}
