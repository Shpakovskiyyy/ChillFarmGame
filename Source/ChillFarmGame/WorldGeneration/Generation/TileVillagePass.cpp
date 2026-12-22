// The pass that places villages: where the villages stand, worked out from the finished map and
// kept in the context. Declared in TileGenerationPasses.h.

#include "Generation/TileGenerationPasses.h"

#include "Generation/TileGenerationContext.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileVillages, Log, All);


void UVillagePass::Execute(FTileGenerationContext& Context) const
{
	// Villages never stand on the farm or a good farm site's plot: the player's farm keeps the best land,
	// and the villages take what is left around it.
	TArray<FTileFarmSite> KeptPlots;
	for (const auto& Site : Context.FarmSites) if (Site.IsGood(Context.FarmSiteSettings)) KeptPlots.Add(Site);
	const auto Home = Context.FindHomePlot();
	if (Home.IsSet()) KeptPlots.Add(Home.GetValue());

	Context.Villages = TileVillageSites::FindVillages(Context.Grid, Settings, KeptPlots, Home);
	UE_LOG(LogTileVillages, Log, TEXT("Placed %d village(s) for seed %d."), Context.Villages.Num(), Context.Seed);
}
