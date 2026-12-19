// Specs for the soil-water readers: every place that used to read ETileFlags::Watered now asks
// Tile.IsWet(), so a later task can change what wet means in one place. Nothing behaves
// differently yet; these specs pin the current behaviour of the readers.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "TileFarming.h"

using namespace TileTestUtils;

namespace SoilWaterReadersSpecPrivate
{
	FTileData MakeReaderTile(ETileType InType, ETileFlags InFlags = ETileFlags::None)
	{
		FTileData Tile;
		Tile.Type = InType;
		Tile.Biome = EBiomeType::Plains;
		Tile.Height = 1;
		Tile.Flags = static_cast<uint8>(InFlags);
		return Tile;
	}
}

using namespace SoilWaterReadersSpecPrivate;


BEGIN_DEFINE_SPEC(FSoilWaterReadersSpec, "ChillFarmGame.Farming.SoilWaterReaders", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSoilWaterReadersSpec)

void FSoilWaterReadersSpec::Define()
{
	Describe("CanWater asks IsWet instead of the flag", [this]()
	{
		It("allows water on dry farmland only", [this]()
		{
			TestTrue(TEXT("Dry farmland"), TileFarming::CanWater(MakeReaderTile(ETileType::Farmland)));
			TestFalse(TEXT("Watered farmland"), TileFarming::CanWater(MakeReaderTile(ETileType::Farmland, ETileFlags::Watered)));
			TestFalse(TEXT("Dry grass"), TileFarming::CanWater(MakeReaderTile(ETileType::Grass)));
		});
	});

	Describe("MakeWater and MakeDry round trip through IsWet", [this]()
	{
		It("wets and dries dry farmland", [this]()
		{
			auto Tile = MakeReaderTile(ETileType::Farmland);
			TestFalse(TEXT("Dry"), Tile.IsWet());

			TileFarming::MakeWater().ApplyTo(Tile);
			TestTrue(TEXT("Wet"), Tile.IsWet());

			TileFarming::MakeDry().ApplyTo(Tile);
			TestFalse(TEXT("Dry again"), Tile.IsWet());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
