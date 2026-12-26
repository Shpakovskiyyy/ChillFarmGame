// The pass that places villages: where the villages stand, worked out from the finished map and
// kept in the context. Declared in TileGenerationPasses.h.

#include "Generation/TileGenerationPasses.h"

#include "Generation/TileGenerationContext.h"
#include "TownSite.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileVillages, Log, All);

namespace TileVillagePassPrivate
{
	// Empty on a map without room for a town.
	FTownPlan FindTown(const FTileGenerationContext& InContext, const FTileFarmSite& InHome)
	{
		FTownInput Input;
		Input.Farm = InHome.GetCenter();
		Input.Seed = InContext.Seed;
		Input.Kept.Append(InContext.GetReservedTiles());
		constexpr int32 FarmMargin = 4;
		for (int32 Y = InHome.Min.Y - FarmMargin; Y <= InHome.GetMax().Y + FarmMargin; ++Y)
		{
			for (int32 X = InHome.Min.X - FarmMargin; X <= InHome.GetMax().X + FarmMargin; ++X) Input.Kept.Add(FIntPoint(X, Y));
		}
		Input.Centre = TownSite::Pick(InContext.Grid, Input, {});
		if (Input.Centre == FIntPoint::NoneValue) return {};
		return TownLayout::Build(InContext.Grid, Input, {});
	}

	void Paint(FTileGenerationContext& Context, const FTownPlan& InTown)
	{
		const auto Street = FTileMutation().SetType(ETileType::Road).SetFertility(0);
		for (const auto* Tiles : { &InTown.StreetTiles, &InTown.SquareTiles })
		{
			for (const auto& Tile : *Tiles) Context.Mutate(Tile, Street, TEXT("Street of the town"));
		}
		const auto Bare = FTileMutation().SetType(ETileType::Dirt);
		for (const auto* Tiles : { &InTown.PathTiles, &InTown.GardenTiles })
		{
			for (const auto& Tile : *Tiles)
			{
				if (Context.Grid.GetTile(Tile).Type != ETileType::Road) Context.Mutate(Tile, Bare, TEXT("Yard in the town"));
			}
		}
	}
}


void UVillagePass::Execute(FTileGenerationContext& Context) const
{
	// Villages never stand on the farm or a good farm site's plot: the player's farm keeps the best land,
	// and the villages take what is left around it.
	TArray<FTileFarmSite> KeptPlots;
	for (const auto& Site : Context.FarmSites) if (Site.IsGood(Context.FarmSiteSettings)) KeptPlots.Add(Site);
	const auto Home = Context.FindHomePlot();
	if (Home.IsSet()) KeptPlots.Add(Home.GetValue());

	// The roads to the villages are part of the map, and a save only fits the map it was made on. Worlds without
	// regions are older ones, so their villages stay where they are.
	auto Rules = Settings;
	if (!Context.Regions.IsEnabled()) Rules.MinLevelTiles = 0;
	Context.Town = {};
	if (bTown && Home.IsSet() && Context.Regions.IsEnabled()) Context.Town = TileVillagePassPrivate::FindTown(Context, Home.GetValue());
	const auto bHasTown = !Context.Town.IsEmpty();
	// The villages are scored by the roads that were there before the town's streets.
	Context.Villages = TileVillageSites::FindVillages(Context.Grid, Rules, KeptPlots, Home, bHasTown ? Context.Town.Centre : TOptional<FIntPoint>());
	TileVillagePassPrivate::Paint(Context, Context.Town);
	UE_LOG(LogTileVillages, Log, TEXT("Placed %d village(s) for seed %d, and a town of %d buildings."), Context.Villages.Num(), Context.Seed, Context.Town.CountBuildings());
}
