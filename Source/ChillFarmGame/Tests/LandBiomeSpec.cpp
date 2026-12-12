// Land tiles never get the Water biome, so only the water passes create water.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BiomeTypeData.h"
#include "BiomeTypeDataSet.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FLandBiomeSpec, "ChillFarmGame.World.LandBiome", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FLandBiomeSpec)

void FLandBiomeSpec::Define()
{
	Describe("Biome blend", [this]()
	{
		It("leaves the Water biome out even when it matches best", [this]()
		{
			auto* Water = MakeBiome(EBiomeType::Water, FVector2D(0.0, 1.0), FVector2D(0.0, 1.0));
			auto* Low = MakeBiome(EBiomeType::Plains, FVector2D(0.0, 0.2), FVector2D(0.0, 1.0));
			auto* High = MakeBiome(EBiomeType::Mountains, FVector2D(0.8, 1.0), FVector2D(0.0, 1.0));

			const auto Blend = MakeBiomeSet({ Water, Low, High })->ResolveBiomeBlend(0.5f, 0.5f);

			TestTrue(TEXT("Primary"), Blend.Primary == Low);
			TestTrue(TEXT("Secondary"), Blend.Secondary == High);
			TestEqual(TEXT("Blend"), Blend.BlendAlpha, 0.5f, 1.e-4f);
		});

		It("gives low land the land biome", [this]()
		{
			auto* Water = MakeBiome(EBiomeType::Water, FVector2D(0.0, 0.3), FVector2D(0.0, 1.0));
			auto* Plains = MakeBiome(EBiomeType::Plains, FVector2D(0.3, 1.0), FVector2D(0.0, 1.0));

			const auto Blend = MakeBiomeSet({ Water, Plains })->ResolveBiomeBlend(0.1f, 0.5f);

			TestTrue(TEXT("Primary"), Blend.Primary == Plains);
			TestNull(TEXT("No secondary"), Blend.Secondary);
		});

		It("has no biome when the set only has water", [this]()
		{
			auto* Water = MakeBiome(EBiomeType::Water, FVector2D(0.0, 1.0), FVector2D(0.0, 1.0));

			const auto Blend = MakeBiomeSet({ Water })->ResolveBiomeBlend(0.5f, 0.5f);

			TestNull(TEXT("No primary"), Blend.Primary);
		});

		It("still finds the Water biome by type", [this]()
		{
			auto* Water = MakeBiome(EBiomeType::Water, FVector2D(0.0, 1.0), FVector2D(0.0, 1.0));

			TestTrue(TEXT("Water"), MakeBiomeSet({ Water })->FindBiome(EBiomeType::Water) == Water);
		});
	});

	Describe("Biomes and Tile Types passes", [this]()
	{
		It("never turns a land tile into water", [this]()
		{
			auto* WaterRules = MakeRuleSet({ MakeRule(ETileType::Water, ETileNoiseSource::Height, 0.f, 1.01f) });
			auto* GrassRules = MakeRuleSet({ MakeRule(ETileType::Grass, ETileNoiseSource::Height, 0.f, 1.01f) });

			FTileGrid Grid = MakeGrid({ TEXT("G") });
			FTileGenerationContext Context(Grid, 1);
			Context.Biomes = MakeBiomeSet({
				MakeBiome(EBiomeType::Water, FVector2D(0.0, 1.0), FVector2D(0.0, 1.0), WaterRules),
				MakeBiome(EBiomeType::Plains, FVector2D(0.6, 1.0), FVector2D(0.0, 1.0), GrassRules),
			});
			Context.DefaultRuleSet = GrassRules;
			Context.HeightField[0] = 0.5f;
			Context.MoistureField[0] = 0.5f;
			Context.DetailField[0] = 0.f;

			NewObject<UBiomeAssignmentPass>()->Execute(Context);
			NewObject<UTileTypePass>()->Execute(Context);

			const auto& Tile = Grid.GetTile(FIntPoint(0, 0));
			TestEq(*this, TEXT("Biome"), Tile.Biome, EBiomeType::Plains);
			TestEq(*this, TEXT("Moisture"), Tile.Moisture, static_cast<uint8>(50));
			TestFalse(TEXT("Not water"), Tile.IsWater());
		});
	});
}

#endif
