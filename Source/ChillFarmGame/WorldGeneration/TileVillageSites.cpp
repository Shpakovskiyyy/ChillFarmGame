#include "TileVillageSites.h"

#include "TileGrid.h"
#include "TileReachability.h"
#include "VillageSites.h"


float TileVillageSites::ScoreTile(int32 InRoadDistance, int32 InWaterDistance, float InFertility,
	const FVillageSettings& InSettings)
{
	// INDEX_NONE (no road or no water on the map) scores 0 for that part, as DistanceScore does.
	const float RoadScore = TileFarmSites::DistanceScore(InRoadDistance, InSettings.RoadNear, InSettings.RoadFar);
	const float WaterScore = TileFarmSites::DistanceScore(InWaterDistance, InSettings.WaterNear, InSettings.WaterFar);
	const float FertilityScore = FMath::Clamp(InFertility / 100.f, 0.f, 1.f);
	// The weights are not exact in float; summing in double keeps whole-number scores exact through the
	// final cast, so a score of exactly 60 stays 60.f.
	const double Sum =
		static_cast<double>(InSettings.RoadWeight)      * RoadScore +
		static_cast<double>(InSettings.WaterWeight)     * WaterScore +
		static_cast<double>(InSettings.FertilityWeight) * FertilityScore;
	return static_cast<float>(100.0 * Sum);
}

TArray<FIntPoint> TileVillageSites::FindVillages(const FTileGrid& InGrid, const FVillageSettings& InSettings,
	TConstArrayView<FTileFarmSite> InExcludeSites, const TOptional<FTileFarmSite>& InHome)
{
	const auto& Layout = InGrid.GetLayout();
	const int32 NumTiles = Layout.NumTiles();
	if (NumTiles == 0) return {};

	TArray<int32> RoadDistances;
	TileFarmSites::ComputeDistanceField(InGrid, [](const FTileData& Tile) { return Tile.Type == ETileType::Road; }, RoadDistances);
	TArray<int32> WaterDistances;
	TileFarmSites::ComputeDistanceField(InGrid, [](const FTileData& Tile) { return Tile.IsWater(); }, WaterDistances);

	const int32 Step = FMath::Max(1, InSettings.CandidateStep);
	const int32 Margin = FMath::Max(0, InSettings.EdgeMargin);
	const FIntPoint Size = InGrid.GetSize();

	TArray<VillageSites::FVillageCandidate> Candidates;
	for (int32 Y = Margin; Y < Size.Y - Margin; Y += Step)
	{
		for (int32 X = Margin; X < Size.X - Margin; X += Step)
		{
			const auto Tile = FIntPoint(X, Y);
			const auto& Data = InGrid.GetTile(Tile);
			if (!TileFarmSites::IsFlatLand(Data)) continue;

			// Villages compete with the player's farm only loosely: good farm plots are off limits,
			// but the tiles around them are fair game.
			bool bExcluded = false;
			for (const auto& Site : InExcludeSites)
			{
				if (Site.Contains(Tile)) { bExcluded = true; break; }
			}
			if (bExcluded) continue;

			// No road or no water anywhere leaves INDEX_NONE in the field, which scores 0 for that part.
			const auto Score = ScoreTile(RoadDistances[Layout.ToIndex(Tile)], WaterDistances[Layout.ToIndex(Tile)],
				Data.Fertility, InSettings);
			Candidates.Add({ Tile, Score });
		}
	}

	if (InHome.IsSet())
	{
		TArray<int32> WalkRegions;
		TileReachability::ComputeWalkRegions(InGrid, WalkRegions);
		const auto Home = InHome->GetCenter();
		const int32 HomeRegion = WalkRegions[Layout.ToIndex(Home)];
		const int64 Near = InSettings.HomeNear;
		const int64 Far = InSettings.HomeFar;
		const auto Nearby = Candidates.FilterByPredicate([&](const VillageSites::FVillageCandidate& Candidate)
		{
			const auto Offset = Candidate.Tile - Home;
			const int64 Distance = static_cast<int64>(Offset.X) * Offset.X + static_cast<int64>(Offset.Y) * Offset.Y;
			return Distance >= Near * Near && Distance <= Far * Far && WalkRegions[Layout.ToIndex(Candidate.Tile)] == HomeRegion;
		});
		// The best of them goes before every other candidate.
		const auto HomeVillage = VillageSites::Pick(Nearby, 1, 0);
		for (auto& Candidate : Candidates) if (HomeVillage.Contains(Candidate.Tile)) Candidate.Score = MAX_flt;
	}

	const int32 Side = FMath::Max(1, InSettings.DensitySide);
	const int32 NumVillages = FMath::Max(InSettings.MinVillages,
		FMath::RoundToInt(NumTiles / static_cast<double>(Side * Side)));
	return VillageSites::Pick(Candidates, NumVillages, FMath::Max(0, InSettings.MinSpacing));
}
