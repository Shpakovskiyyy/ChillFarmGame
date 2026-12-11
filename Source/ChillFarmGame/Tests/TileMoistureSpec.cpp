// Moisture from the distance to water: the pure rules and how the Terrain Noise pass uses them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileMoisture.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FTileMoistureSpec, "ChillFarmGame.World.Moisture", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileMoistureSpec)

void FTileMoistureSpec::Define()
{
	Describe("Distance to water", [this]()
	{
		It("counts steps in the four direct directions", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("WGGG"), TEXT("GGGG") });
			TArray<int32> Distance;
			TileMoisture::ComputeWaterDistance(Grid, Distance);

			if (!TestEq(*this, TEXT("One entry per tile"), Distance.Num(), 8)) return;
			TestEq(*this, TEXT("Water"), Distance[0], 0);
			TestEq(*this, TEXT("(1,0)"), Distance[1], 1);
			TestEq(*this, TEXT("(3,0)"), Distance[3], 3);
			TestEq(*this, TEXT("(3,1)"), Distance[7], 4);
		});

		It("takes the nearest of several waters", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("WGGGW") });
			TArray<int32> Distance;
			TileMoisture::ComputeWaterDistance(Grid, Distance);

			if (!TestEq(*this, TEXT("One entry per tile"), Distance.Num(), 5)) return;
			TestEq(*this, TEXT("(2,0)"), Distance[2], 2);
			TestEq(*this, TEXT("(3,0)"), Distance[3], 1);
		});

		It("has no distance on a map without water", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GG") });
			TArray<int32> Distance;
			TileMoisture::ComputeWaterDistance(Grid, Distance);

			if (!TestEq(*this, TEXT("One entry per tile"), Distance.Num(), 2)) return;
			TestEq(*this, TEXT("(0,0)"), Distance[0], static_cast<int32>(INDEX_NONE));
			TestEq(*this, TEXT("(1,0)"), Distance[1], static_cast<int32>(INDEX_NONE));
		});
	});

	Describe("Blend", [this]()
	{
		It("is wetter next to water than far from it", [this]()
		{
			TestEqual(TEXT("1 step"), TileMoisture::BlendWithWater(0.5f, 1, 0.4f, 10), 0.66f, 0.001f);
			TestEqual(TEXT("10 steps"), TileMoisture::BlendWithWater(0.5f, 10, 0.4f, 10), 0.3f, 0.001f);
			TestEqual(TEXT("25 steps"), TileMoisture::BlendWithWater(0.5f, 25, 0.4f, 10), 0.3f, 0.001f);
			TestEqual(TEXT("No water"), TileMoisture::BlendWithWater(0.5f, INDEX_NONE, 0.4f, 10), 0.3f, 0.001f);
		});

		It("leaves the noise alone without a weight or a range", [this]()
		{
			TestEqual(TEXT("Weight 0"), TileMoisture::BlendWithWater(0.7f, 1, 0.f, 10), 0.7f, 0.001f);
			TestEqual(TEXT("Range 0"), TileMoisture::BlendWithWater(0.7f, 1, 0.4f, 0), 0.7f, 0.001f);
		});
	});

	Describe("Terrain Noise pass", [this]()
	{
		It("is off by default", [this]()
		{
			TestEqual(TEXT("Weight"), NewObject<UTerrainNoisePass>()->WaterMoistureWeight, 0.f, 0.f);
		});

		It("blends the moisture of land tiles and leaves water tiles alone", [this]()
		{
			auto* Plain = NewObject<UTerrainNoisePass>();
			Plain->WaterLevel = 0.5f;
			FTileGrid PlainGrid(MakeLayout(96, 96));
			FTileGenerationContext PlainContext(PlainGrid, 8);
			Plain->Execute(PlainContext);

			auto* Wet = NewObject<UTerrainNoisePass>();
			Wet->WaterLevel = 0.5f;
			Wet->WaterMoistureWeight = 0.4f;
			Wet->WaterMoistureRange = 10;
			FTileGrid WetGrid(MakeLayout(96, 96));
			FTileGenerationContext WetContext(WetGrid, 8);
			Wet->Execute(WetContext);

			TArray<int32> Distance;
			TileMoisture::ComputeWaterDistance(WetGrid, Distance);
			if (!TestEq(*this, TEXT("One entry per tile"), Distance.Num(), WetGrid.GetLayout().NumTiles())) return;

			int32 Mismatches = 0;
			int32 WaterTiles = 0;
			for (int32 Index = 0; Index < Distance.Num(); ++Index)
			{
				const float Noise = PlainContext.MoistureField[Index];
				const bool bWater = Distance[Index] == 0;
				WaterTiles += bWater ? 1 : 0;
				const float Expected = bWater ? Noise : TileMoisture::BlendWithWater(Noise, Distance[Index], 0.4f, 10);
				if (!FMath::IsNearlyEqual(WetContext.MoistureField[Index], Expected, 0.001f)) ++Mismatches;
			}
			TestTrue(TEXT("The map has water"), WaterTiles > 0);
			TestTrue(TEXT("The map has land"), WaterTiles < Distance.Num());
			TestEq(*this, TEXT("Mismatching tiles"), Mismatches, 0);
		});
	});
}

#endif
