#include "PestSpread.h"

namespace PestSpread
{
	namespace PestSpreadPrivate
	{
		// Keeps the pest roll apart from the storm roll on the same tile and day.
		constexpr uint32 PestSaltTag = 0x50455354u;
		// And the first pests of a field apart from those that spread.
		constexpr uint32 PestStartSaltTag = 0x53544152u;

		// Two different large odd multipliers, so (X, Y) and (Y, X) roll different numbers.
		uint32 TileSalt(const FIntPoint& InTile)
		{
			return static_cast<uint32>(InTile.X) * 73856093u ^ static_cast<uint32>(InTile.Y) * 19349663u ^ PestSaltTag;
		}

		const FIntPoint NeighbourOffsets[4] = {
			FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)
		};
	}

	bool Starts(int32 InSeed, int32 InDay, const FIntPoint& InTile, int32 InChancePercent)
	{
		using namespace PestSpreadPrivate;
		const float Threshold = static_cast<float>(FMath::Clamp(InChancePercent, 0, 100)) / 100.f;
		return WeatherRules::Roll01(InSeed, InDay, TileSalt(InTile) ^ PestStartSaltTag) < Threshold;
	}

	TSet<FIntPoint> Spread(const TMap<FIntPoint, FName>& InCrops, const TSet<FIntPoint>& InInfested, int32 InSeed, int32 InDay, int32 InChancePercent)
	{
		using namespace PestSpreadPrivate;
		const float Threshold = static_cast<float>(FMath::Clamp(InChancePercent, 0, 100)) / 100.f;

		// Old infested tiles stay, unless the crop is no longer planted there.
		TSet<FIntPoint> Result;
		for (const FIntPoint& InfestedTile : InInfested)
		{
			if (InCrops.Contains(InfestedTile))
			{
				Result.Add(InfestedTile);
			}
		}

		// Candidates: the 4-neighbours of an infested tile with the same crop name. A tile adjacent to
		// two infested crops is a candidate once, so it rolls once.
		TSet<FIntPoint> Candidates;
		for (const FIntPoint& InfestedTile : Result)
		{
			const FName CropName = *InCrops.Find(InfestedTile);
			for (const FIntPoint& Offset : NeighbourOffsets)
			{
				const FIntPoint Neighbour = InfestedTile + Offset;
				const FName* NeighbourCrop = InCrops.Find(Neighbour);
				if (NeighbourCrop && *NeighbourCrop == CropName)
				{
					Candidates.Add(Neighbour);
				}
			}
		}

		for (const FIntPoint& Candidate : Candidates)
		{
			if (WeatherRules::Roll01(InSeed, InDay, TileSalt(Candidate)) < Threshold)
			{
				Result.Add(Candidate);
			}
		}
		return Result;
	}
}
