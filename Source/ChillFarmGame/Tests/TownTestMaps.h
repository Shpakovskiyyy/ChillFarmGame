#pragma once

// The game's own maps for the town reports: the generator's passes with the built-in regions on, the
// real biome set and tile rules. Test-only: include it from Tests/*.cpp files only.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "BiomeTypeDataSet.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"
#include "TileGrid.h"
#include "TilesGenerationRuleSet.h"
#include "TileWorldGenerator.h"
#include "TownLayout.h"

namespace TownTestMaps
{
	inline constexpr int32 MapSide = 2048;

	// Buildings with no street, square or road where their door looks, at most a front yard of two tiles away.
	// Ask before a road is laid over the finished plan.
	inline int32 CountStreetless(const FTileGrid& InGrid, const FTownPlan& InPlan)
	{
		constexpr int32 FrontYard = 2;
		TSet<FIntPoint> Paved(InPlan.StreetTiles);
		Paved.Append(InPlan.SquareTiles);
		int32 Count = 0;
		for (const auto& Building : InPlan.Buildings)
		{
			const auto Ahead = TileData::GetDirectionOffset(Building.Facing);
			auto bFaces = false;
			for (int32 Step = 0; Step <= FrontYard && !bFaces; ++Step)
			{
				const auto Tile = Building.Door + Ahead * Step;
				const auto* Data = InGrid.FindTile(Tile);
				bFaces = Paved.Contains(Tile) || (Data && Data->Type == ETileType::Road);
			}
			Count += bFaces ? 0 : 1;
		}
		return Count;
	}

	// One generated map. The context points at the grid, so keep the two together.
	struct FTownMap
	{
		TUniquePtr<FTileGrid> Grid;
		TUniquePtr<FTileGenerationContext> Context;
	};

	// Every pass a new world runs, up to and including Village Roads. Resources are left out: trees do
	// not decide where a building may stand. Without InVillageRoads the map is as a pass before that one
	// finds it, which is where a town would be laid out.
	inline bool Generate(int32 InSeed, FTownMap& OutMap, bool bInVillageRoads = true)
	{
		const auto* Generator = GetDefault<ATileWorldGenerator>();
		const auto* Biomes = LoadObject<UBiomeTypeDataSet>(nullptr,
			TEXT("/Game/ChillFarmGame/GenerationTest/DA_BiomesSet.DA_BiomesSet"));
		auto* Rules = LoadObject<UTilesGenerationRuleSet>(nullptr,
			TEXT("/Game/ChillFarmGame/GenerationTest/TileGenerationRules/DA_Tiles_GenerationRules_Default.DA_Tiles_GenerationRules_Default"));
		if (!Biomes || !Rules) return false;

		auto Layout = Generator->MakeLayout();
		Layout.Size = FIntPoint(MapSide, MapSide);
		OutMap.Grid = MakeUnique<FTileGrid>(Layout);
		OutMap.Context = MakeUnique<FTileGenerationContext>(*OutMap.Grid, InSeed);
		OutMap.Context->Biomes = Biomes;
		OutMap.Context->DefaultRuleSet = Rules;
		OutMap.Context->FarmSiteSettings = Generator->GetFarmSiteSettings();

		auto Passes = Generator->MakePassList(true);
		Passes.RemoveAll([bInVillageRoads](const UTileGenerationPass* Pass)
		{
			return Pass && (Pass->IsA<UResourcePass>() || (!bInVillageRoads && Pass->IsA<UVillageRoadPass>()));
		});
		return TileGeneration::RunPasses(Passes, *OutMap.Context);
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
