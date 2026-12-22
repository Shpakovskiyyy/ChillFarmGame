#include "Birds.h"

#include "Scarecrow.h"
#include "WeatherRules.h"


namespace Birds
{
	bool IsVisited(int32 InSeed, int32 InDay, const FIntPoint& InTile, int32 InChancePercent)
	{
		// Two different large odd multipliers, so (X, Y) and (Y, X) roll different numbers.
		const uint32 Salt = (static_cast<uint32>(InTile.X) * 83492791u) ^ (static_cast<uint32>(InTile.Y) * 50331653u) ^ 0x42495244u;
		const auto Threshold = static_cast<float>(FMath::Clamp(InChancePercent, 0, 100)) / 100.f;
		return WeatherRules::Roll01(InSeed, InDay, Salt) < Threshold;
	}

	TSet<FIntPoint> GetVisited(int32 InSeed, int32 InDay, TConstArrayView<FIntPoint> InCrops, TConstArrayView<FIntPoint> InScarecrows)
	{
		TSet<FIntPoint> Visited;
		const auto Season = FarmCalendar::GetSeason(InDay);
		for (const auto& Tile : InCrops)
		{
			const int32 Chance = Scarecrow::GetBirdChancePercent(Season, Scarecrow::IsCovered(Tile, InScarecrows));
			if (IsVisited(InSeed, InDay, Tile, Chance)) Visited.Add(Tile);
		}
		return Visited;
	}
}
