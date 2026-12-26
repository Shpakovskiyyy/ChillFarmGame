#include "Generation/TileGenerationContext.h"

#include "TileReachability.h"


TOptional<FTileFarmSite> FTileGenerationContext::FindHomePlot() const
{
	// The plot when all of it is flat land on one level.
	const auto MakeFlatPlot = [this](const FIntPoint& InMin, int32 InSize) -> TOptional<FTileFarmSite>
	{
		FTileFarmSite Plot;
		Plot.Min = InMin;
		Plot.Size = InSize;
		const auto* First = Grid.FindTile(InMin);
		if (!First || !Grid.Contains(Plot.GetMax())) return {};

		for (int32 Y = InMin.Y; Y <= Plot.GetMax().Y; ++Y)
		{
			for (int32 X = InMin.X; X <= Plot.GetMax().X; ++X)
			{
				const auto& Tile = Grid.GetTile(FIntPoint(X, Y));
				if (!TileFarmSites::IsFlatLand(Tile) || Tile.Height != First->Height) return {};
			}
		}
		Plot.Level = First->Height;
		return Plot;
	};

	if (ChosenFarmSite != FIntPoint::NoneValue)
	{
		const auto Plot = MakeFlatPlot(ChosenFarmSite, FMath::Max(MinFarmPlotSideTiles, FarmSiteSettings.PlotSize));
		if (Plot.IsSet()) return Plot;
	}

	if (const auto* Home = Grid.FindTile(HomeTile); Home && TileReachability::IsWalkable(*Home))
	{
		for (int32 Radius = HomeRadiusTiles; Radius > 0; --Radius)
		{
			const auto Plot = MakeFlatPlot(HomeTile - FIntPoint(Radius, Radius), 2 * Radius + 1);
			if (Plot.IsSet()) return Plot;
		}

		// Uneven ground, or a road: the one tile the player stands on.
		FTileFarmSite Plot;
		Plot.Min = HomeTile;
		Plot.Size = 1;
		Plot.Level = Home->Height;
		return Plot;
	}

	if (FarmSites.IsEmpty()) return {};
	return FarmSites[0];
}

TArray<FIntPoint> FTileGenerationContext::GetReservedTiles() const
{
	TArray<FTileFarmSite> Plots;
	for (const auto& Site : FarmSites) if (Site.IsGood(FarmSiteSettings)) Plots.Add(Site);
	if (const auto Home = FindHomePlot(); Home.IsSet()) Plots.Add(Home.GetValue());

	auto Tiles = KeptFields.Array();
	for (const auto& Plot : Plots)
	{
		for (int32 Y = Plot.Min.Y; Y <= Plot.GetMax().Y; ++Y)
		{
			for (int32 X = Plot.Min.X; X <= Plot.GetMax().X; ++X) Tiles.Add(FIntPoint(X, Y));
		}
	}
	return Tiles;
}
