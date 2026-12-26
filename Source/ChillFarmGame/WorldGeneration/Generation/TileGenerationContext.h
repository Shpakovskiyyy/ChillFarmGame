#pragma once

#include "CoreMinimal.h"
#include "TileGrid.h"
#include "TileMutation.h"
#include "TileFarmSites.h"
#include "RegionRules.h"
#include "ResourceType.h"
#include "TownLayout.h"

class UBiomeTypeDataSet;
class UTilesGenerationRuleSet;


// Everything a generation pass may read or write.
//
// Passes never touch a world, an actor or the subsystem: they work on the grid in this context.
// That keeps generation deterministic, testable without a level, and movable to a worker thread later.
struct FTileGenerationContext
{
	explicit FTileGenerationContext(FTileGrid& InGrid, int32 InSeed)
		: Grid(InGrid)
		, Seed(InSeed)
	{
		const int32 NumTiles = Grid.GetLayout().NumTiles();
		HeightField.SetNumZeroed(NumTiles);
		MoistureField.SetNumZeroed(NumTiles);
		DetailField.SetNumZeroed(NumTiles);
	}

	FTileGrid& Grid;
	const int32 Seed;

	// One neutral profile until a layout supplies region weights and their profiles.
	RegionRules::FMap Regions;

	// Continuous noise per tile. Relief can raise height above the usual 0..1 range.
	// They are generation-only intermediate data and are not stored in FTileData.
	TArray<float> HeightField;
	TArray<float> MoistureField;
	TArray<float> DetailField;

	// Height noise at and below which a tile is water, set by the terrain pass. Elevation is measured
	// from here.
	float WaterLevel = 0.f;

	// Written by the Lakes and Rivers pass, read by Terraces (TileAlgorithms::ClampLevelsWithWater) so it
	// keeps water below its banks: per tile the flat body (lake or sea) it belongs to, INDEX_NONE for
	// rivers and land, and pairs (From, To) of water tiles where To is never above From (a river's flow,
	// a widened river tile beside its path). Empty when the pass did not run.
	TArray<int32> WaterBody;
	TArray<TPair<int32, int32>> WaterNeverAbove;

	// Sparse limits for Terraces. A bank follows its lake even if an incoming river lowers it.
	struct FLakeBank
	{
		int32 Index;
		int32 Body;
		int32 MaxRise;
	};
	TArray<FLakeBank> LakeBanks;

	// Accepted springs and their downstream paths, before widening.
	TArray<TArray<int32>> Rivers;

	// The first routes are independent main stems. Later paths may share their lower reaches.
	int32 MainRiverCount = 0;

	// What a farm site is, for the passes that lay roads to sites and check them.
	FFarmSiteSettings FarmSiteSettings;
	static inline constexpr int32 MinFarmPlotSideTiles = 2;

	// Written by the Farm Sites pass: the sites of the finished map, best first.
	TArray<FTileFarmSite> FarmSites;

	// Written by the Villages pass: the picked village tiles, best first. Derived from the finished
	// map, never saved: it is worked out again from the seed every time.
	TArray<FIntPoint> Villages;

	// Written by the Villages pass: the town near the farm, whose streets are painted on the map. Empty when there is
	// none; then the first of Villages is the farm's own.
	FTownPlan Town;

	// North-west tile of the plot picked as the farm (FIntPoint::NoneValue when none). Kept clear like
	// the good sites, whatever its score.
	FIntPoint ChosenFarmSite = FIntPoint::NoneValue;

	// The farm stays where ChosenFarmSite and HomeTile say, and the Farm Sites pass does not move it to a farm
	// region: a farm saved before there were regions (FFarmHome).
	bool bKeepFarm = false;

	// The fields of such a farm (FFarmHome::Fields): roads go round them and no building takes them.
	TSet<FIntPoint> KeptFields;

	// The tile of the PlayerStart, where the farm is when no plot is chosen. NoneValue when there is none.
	FIntPoint HomeTile = FIntPoint::NoneValue;

	// Without a chosen plot, the farm takes this many tiles around the start, where the ground is flat enough.
	// Its stations stand there.
	static inline constexpr int32 HomeRadiusTiles = 5;

	// Where the player's farm is: the chosen plot, else the largest flat square around the start, else the
	// best site. Villages and their roads stay off it. Unset on a map without land for one.
	TOptional<FTileFarmSite> FindHomePlot() const;

	// Every tile of the farm's plot and the good sites' plots, which no village building may take.
	TArray<FIntPoint> GetReservedTiles() const;

	// Written by the Resources pass: every placed resource, in grid order (row by row).
	TArray<FTileResource> Resources;

	// Assets shared by several passes.
	const UBiomeTypeDataSet* Biomes = nullptr;
	UTilesGenerationRuleSet* DefaultRuleSet = nullptr;

	// Reported in every change this context makes.
	const UObject* Instigator = nullptr;

	// Called for every applied change when set. Building the change costs a copy of the tile,
	// so leave it empty when nobody records history.
	TFunction<void(const FTileChange&)> OnChange;

	// Set by the pipeline before each pass so changes can say which step made them.
	FName CurrentStep = NAME_None;

	const FTileGridLayout& GetLayout() const { return Grid.GetLayout(); }
	int32 ToIndex(const FIntPoint& InTile) const { return Grid.GetLayout().ToIndex(InTile); }

	// A random stream that depends only on the seed and the salt, so each pass gets its own
	// numbers and adding or removing a pass does not reshuffle the others.
	FRandomStream MakeStream(uint32 InSalt) const
	{
		constexpr uint32 SeedHashMultiplier = 2654435761u;
		constexpr uint32 SaltHashOffset = 0x9E3779B9u;
		const uint32 Mixed = static_cast<uint32>(Seed) * SeedHashMultiplier ^ (InSalt + SaltHashOffset);
		return FRandomStream(static_cast<int32>(Mixed));
	}

	// The only way passes change tiles.
	ETileField Mutate(const FIntPoint& InTile, const FTileMutation& InMutation, FName InReason = NAME_None)
	{
		if (!OnChange)
		{
			return Grid.ApplyMutation(InTile, InMutation);
		}

		FTileChange Change;
		Change.ChangedFields = Grid.ApplyMutation(InTile, InMutation, &Change.Before);
		if (Change.ChangedFields == ETileField::None) return ETileField::None;

		Change.Coordinates = InTile;
		Change.After = Grid.GetTile(InTile);
		Change.Context.Source = ETileMutationSource::WorldGeneration;
		Change.Context.Step = CurrentStep;
		Change.Context.Reason = InReason;
		Change.Context.Instigator = Instigator;

		OnChange(Change);
		return Change.ChangedFields;
	}
};
