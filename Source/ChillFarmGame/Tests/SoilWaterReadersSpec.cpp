// The soil water level determines wetness and whether farmland can take another pour.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileFarming.h"

using namespace TileTestUtils;

namespace SoilWaterReadersSpecPrivate
{
	FTileData MakeReaderTile(ETileType InType, uint8 InWater = 0)
	{
		FTileData Tile;
		Tile.Type = InType;
		Tile.Biome = EBiomeType::Plains;
		Tile.Height = 1;
		Tile.Water = InWater;
		return Tile;
	}
}


BEGIN_DEFINE_SPEC(FSoilWaterReadersSpec, "ChillFarmGame.Farming.SoilWaterReaders", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSoilWaterReadersSpec)

void FSoilWaterReadersSpec::Define()
{
	using namespace SoilWaterReadersSpecPrivate;

	Describe("CanWater", [this]()
	{
		It("allows more water on wet farmland until it is full", [this]()
		{
			TestTrue(TEXT("Dry farmland"), TileFarming::CanWater(MakeReaderTile(ETileType::Farmland)));
			TestTrue(TEXT("Wet farmland"), TileFarming::CanWater(MakeReaderTile(ETileType::Farmland, 40)));
			TestFalse(TEXT("Full farmland"), TileFarming::CanWater(MakeReaderTile(ETileType::Farmland, 100)));
			TestFalse(TEXT("Dry grass"), TileFarming::CanWater(MakeReaderTile(ETileType::Grass)));
		});
	});

	Describe("IsWet", [this]()
	{
		It("wets and dries dry farmland", [this]()
		{
			auto Tile = MakeReaderTile(ETileType::Farmland);
			TestFalse(TEXT("Dry"), Tile.IsWet());

			TileFarming::MakeWater(Tile, 40).ApplyTo(Tile);
			TestTrue(TEXT("Wet"), Tile.IsWet());

			TileFarming::MakeWater(Tile, -40).ApplyTo(Tile);
			TestFalse(TEXT("Dry again"), Tile.IsWet());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
