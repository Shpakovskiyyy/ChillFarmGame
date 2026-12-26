#include "TileVillageSites.h"

#include "TileGrid.h"
#include "TileReachability.h"
#include "VillageLayout.h"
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

TArray<int32> TileVillageSites::CountLevelTiles(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres,
	TConstArrayView<FTileFarmSite> InExcludeSites)
{
	TArray<int32> Counts;
	Counts.SetNumZeroed(InCentres.Num());
	TMap<uint8, TArray<int32>> CentresAtHeight;
	for (int32 Index = 0; Index < InCentres.Num(); ++Index)
	{
		if (const auto* Tile = InGrid.FindTile(InCentres[Index])) CentresAtHeight.FindOrAdd(Tile->Height).Add(Index);
	}

	const auto& Layout = InGrid.GetLayout();
	const auto Size = InGrid.GetSize();
	TBitArray<> Excluded(false, Layout.NumTiles());
	for (const auto& Site : InExcludeSites)
	{
		for (int32 Y = Site.Min.Y; Y < Site.Min.Y + Site.Size; ++Y)
		{
			for (int32 X = Site.Min.X; X < Site.Min.X + Site.Size; ++X)
			{
				if (InGrid.Contains(FIntPoint(X, Y))) Excluded[Layout.ToIndex(FIntPoint(X, Y))] = true;
			}
		}
	}

	// Sums[X, Y] counts the level tiles north-west of (X, Y), so any square is four reads.
	const int32 Row = Size.X + 1;
	TArray<int32> Sums;
	Sums.SetNumZeroed(Row * (Size.Y + 1));
	constexpr int32 Reach = VillageLayout::MaxPlacementDistance;
	for (const auto& [Height, Indices] : CentresAtHeight)
	{
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			int32 InRow = 0;
			for (int32 X = 0; X < Size.X; ++X)
			{
				const int32 Index = Layout.ToIndex(FIntPoint(X, Y));
				if (!Excluded[Index] && VillageLayout::IsBuildableGround(InGrid.GetTiles()[Index], Height)) ++InRow;
				Sums[(Y + 1) * Row + X + 1] = Sums[Y * Row + X + 1] + InRow;
			}
		}
		for (const int32 Index : Indices)
		{
			const FIntPoint Min(FMath::Max(InCentres[Index].X - Reach, 0), FMath::Max(InCentres[Index].Y - Reach, 0));
			const FIntPoint End(FMath::Min(InCentres[Index].X + Reach + 1, Size.X), FMath::Min(InCentres[Index].Y + Reach + 1, Size.Y));
			Counts[Index] = Sums[End.Y * Row + End.X] - Sums[Min.Y * Row + End.X] - Sums[End.Y * Row + Min.X] + Sums[Min.Y * Row + Min.X];
		}
	}
	return Counts;
}

TArray<FIntPoint> TileVillageSites::FindVillages(const FTileGrid& InGrid, const FVillageSettings& InSettings,
	TConstArrayView<FTileFarmSite> InExcludeSites, const TOptional<FTileFarmSite>& InHome, const TOptional<FIntPoint>& InTown)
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
			if (InTown.IsSet() && (Tile - InTown.GetValue()).SizeSquared() < FMath::Square(InSettings.MinSpacing)) continue;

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

	if (InSettings.MinLevelTiles > 0)
	{
		TArray<FIntPoint> Centres;
		Centres.Reserve(Candidates.Num());
		for (const auto& Candidate : Candidates) Centres.Add(Candidate.Tile);
		const auto LevelTiles = CountLevelTiles(InGrid, Centres, InExcludeSites);
		// Behind every place with room, and still in order among themselves.
		constexpr float CrampedScore = 0.001f;
		for (int32 Index = 0; Index < Candidates.Num(); ++Index) if (LevelTiles[Index] < InSettings.MinLevelTiles) Candidates[Index].Score *= CrampedScore;
	}

	if (InHome.IsSet() && !InTown.IsSet())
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
		FMath::RoundToInt(NumTiles / static_cast<double>(Side * Side))) - (InTown.IsSet() ? 1 : 0);
	return VillageSites::Pick(Candidates, FMath::Max(0, NumVillages), FMath::Max(0, InSettings.MinSpacing));
}
