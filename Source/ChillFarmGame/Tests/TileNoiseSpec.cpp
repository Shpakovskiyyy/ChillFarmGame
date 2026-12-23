// Specs for the noise generation is built on (D106): the engine's, but the same in every build.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileNoise.h"

BEGIN_DEFINE_SPEC(FTileNoiseSpec, "ChillFarmGame.World.TileNoise", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileNoiseSpec)

void FTileNoiseSpec::Define()
{
	Describe("TileNoise::Perlin2D", [this]()
	{
		It("is the engine's noise in the editor, so existing maps stay as they are", [this]()
		{
			constexpr int32 Side = 700;
			int32 Different = 0;
			for (int32 Y = 0; Y < Side; ++Y)
			{
				for (int32 X = 0; X < Side; ++X)
				{
					// Over more than one period, on both sides of zero, and through whole points.
					const FVector2D Point((X - Side / 2) * 0.8125, (Y - Side / 2) * 1.037);
					if (TileNoise::Perlin2D(Point) != FMath::PerlinNoise2D(Point)) ++Different;
				}
			}
			TestEqual(TEXT("Points that differ"), Different, 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
