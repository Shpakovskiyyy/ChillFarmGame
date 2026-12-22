// Untended farmland reverts to dirt after 3 neglected nights, then to grass after 5 more. No world:
// the subsystems are created by hand and bound to each other, one It per rule.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropType.h"
#include "CropSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmlandRevert.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace FarmlandRevertSpecPrivate
{
	// A tile world, its crops, the farmland revert tracker and the day cycle, wired the way a real
	// world wires them. CropsSpec's FFarm plus the revert subsystem.
	struct FFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UFarmlandRevertSubsystem* Revert = nullptr;
		UDayCycleSubsystem* Days = nullptr;

		explicit FFarm(std::initializer_list<const TCHAR*> InRows)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid(InRows));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Revert = NewObject<UFarmlandRevertSubsystem>();
			Revert->Bind(*Tiles, *Crops);
			Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops, Revert);
		}

		void Till(const FIntPoint& InTile) const
		{
			Tiles->MutateTile(InTile, TileFarming::MakeTill(), FTileChangeContext());
		}

		void Water(const FIntPoint& InTile) const
		{
			const auto& Tile = Tiles->GetGrid().GetTile(InTile);
			Tiles->MutateTile(InTile, TileFarming::MakeWater(Tile, 40), FTileChangeContext());
		}

		void Plant(const FIntPoint& InTile) const
		{
			// The placeholder crop is plantable (CropGrowth::IsPlantable); one per test tile.
			Crops->Plant(InTile, *GetDefault<UCropType>());
		}

		ETileType TypeAt(const FIntPoint& InTile) const
		{
			return Tiles->GetGrid().GetTile(InTile).Type;
		}
	};
}

BEGIN_DEFINE_SPEC(FFarmlandRevertSpec, "ChillFarmGame.Farming.FarmlandRevert", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmlandRevertSpec)

void FFarmlandRevertSpec::Define()
{
	// Inside Define, not at file scope: in a unity build other specs' private names would clash.
	using namespace FarmlandRevertSpecPrivate;

	Describe("Neglected farmland", [this]()
	{
		It("leaves empty dry farmland alone for 2 nights and dirt on the 3rd", [this]()
		{
			FFarm Farm({ TEXT("F") });
			const FIntPoint Tile(0, 0);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Night 1"), Farm.TypeAt(Tile), ETileType::Farmland);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Night 2"), Farm.TypeAt(Tile), ETileType::Farmland);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Night 3"), Farm.TypeAt(Tile), ETileType::Dirt);
		});

		It("leaves the same tile dirt for 4 more nights and grass on the 5th", [this]()
		{
			FFarm Farm({ TEXT("F") });
			const FIntPoint Tile(0, 0);
			for (int32 Night = 0; Night < 3; Night++) Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Reverted on night 3"), Farm.TypeAt(Tile), ETileType::Dirt);
			for (int32 Night = 0; Night < 4; Night++)
			{
				Farm.Days->StartNextDay();
				TestEq(*this, TEXT("Still dirt"), Farm.TypeAt(Tile), ETileType::Dirt);
			}
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Grass on the 5th more night"), Farm.TypeAt(Tile), ETileType::Grass);
		});

		It("counts from zero again when the day is watered", [this]()
		{
			FFarm Farm({ TEXT("F") });
			const FIntPoint Tile(0, 0);
			Farm.Days->StartNextDay();
			Farm.Days->StartNextDay();
			Farm.Water(Tile);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Night 3, watered"), Farm.TypeAt(Tile), ETileType::Farmland);
			// Water goes from 25 to 10 to 0. Both nights start wet.
			Farm.Days->StartNextDay();
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("No neglect before evaporation"), Farm.Revert->GetTrackedCount(), 0);
			Farm.Days->StartNextDay();
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("2 further neglected nights"), Farm.TypeAt(Tile), ETileType::Farmland);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("3rd further neglected night"), Farm.TypeAt(Tile), ETileType::Dirt);
		});

		It("never reverts farmland that carries a crop", [this]()
		{
			FFarm Farm({ TEXT("F") });
			const FIntPoint Tile(0, 0);
			Farm.Plant(Tile);
			for (int32 Night = 0; Night < 10; Night++) Farm.Days->StartNextDay();
			TestEq(*this, TEXT("After 10 nights"), Farm.TypeAt(Tile), ETileType::Farmland);
		});

		It("never touches dirt that was never farmland", [this]()
		{
			FFarm Farm({ TEXT("D") });
			const FIntPoint Tile(0, 0);
			for (int32 Night = 0; Night < 20; Night++) Farm.Days->StartNextDay();
			TestEq(*this, TEXT("After 20 nights"), Farm.TypeAt(Tile), ETileType::Dirt);
			TestEq(*this, TEXT("Nothing tracked"), Farm.Revert->GetTrackedCount(), 0);
		});

		It("makes tilled reverted dirt ordinary farmland again", [this]()
		{
			FFarm Farm({ TEXT("F") });
			const FIntPoint Tile(0, 0);
			for (int32 Night = 0; Night < 3; Night++) Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Reverted"), Farm.TypeAt(Tile), ETileType::Dirt);
			Farm.Till(Tile);
			TestEq(*this, TEXT("Tilled again"), Farm.TypeAt(Tile), ETileType::Farmland);
			Farm.Days->StartNextDay();
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("2 neglected nights"), Farm.TypeAt(Tile), ETileType::Farmland);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("3rd neglected night"), Farm.TypeAt(Tile), ETileType::Dirt);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
