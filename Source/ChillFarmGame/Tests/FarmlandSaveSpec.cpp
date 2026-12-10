// Saving and loading the farmland neglect counts: the counts a save carries decide how far a
// neglected tile is on its way back to nature after a load. "Load into a new farm" means a second
// set of systems on the same generated map. No world needed: subsystems are created by hand and
// bound to each other, one It per example that must hold.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmlandRevert.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace FarmlandSaveSpecPrivate
{
	// The one tile of every example. Here and not a local of Define: the test bodies do not capture locals.
	const FIntPoint FarmTile(0, 0);

	// A tile world, its crops, the farmland revert tracker, the day cycle and the save system,
	// wired the way a real world wires them. FarmlandRevertSpec's FSaveNeglectFarm plus the save system.
	struct FSaveNeglectFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UFarmlandRevertSubsystem* Revert = nullptr;
		UDayCycleSubsystem* Days = nullptr;
		UFarmSaveSubsystem* Save = nullptr;

		explicit FSaveNeglectFarm(std::initializer_list<const TCHAR*> InRows)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid(InRows));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Revert = NewObject<UFarmlandRevertSubsystem>();
			Revert->Bind(*Tiles, *Crops);
			Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops, Revert);
			Save = NewObject<UFarmSaveSubsystem>();
			Save->Bind(*Tiles, *Crops, Days, Revert);
		}

		void Till(const FIntPoint& InTile) const
		{
			Tiles->MutateTile(InTile, TileFarming::MakeTill(), FTileChangeContext());
		}

		void Nights(int32 InCount) const
		{
			for (int32 Night = 0; Night < InCount; ++Night) Days->StartNextDay();
		}

		ETileType TypeAt(const FIntPoint& InTile) const
		{
			return Tiles->GetGrid().GetTile(InTile).Type;
		}

		UFarmSaveGame* Capture() const
		{
			auto* Result = NewObject<UFarmSaveGame>();
			Save->Capture(*Result);
			return Result;
		}
	};
}

BEGIN_DEFINE_SPEC(FFarmlandSaveSpec, "ChillFarmGame.Farming.FarmlandSave", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmlandSaveSpec)

void FFarmlandSaveSpec::Define()
{
	using namespace FarmlandSaveSpecPrivate;

	Describe("Neglect counts across save and load", [this]()
	{
		It("makes farmland saved with 2 neglected nights dirt after 1 more night in a new farm", [this]()
		{
			const auto Played = FSaveNeglectFarm({ TEXT("F") });
			Played.Nights(2);
			const auto* Save = Played.Capture();

			const auto Fresh = FSaveNeglectFarm({ TEXT("F") });
			FString Error;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, &Error));
			TestEq(*this, TEXT("No error"), Error, FString());

			Fresh.Nights(1);
			TestEq(*this, TEXT("Dirt after 1 more night"), Fresh.TypeAt(FarmTile), ETileType::Dirt);
		});

		It("keeps dirt saved mid-count: still dirt after 1 more night, grass after the 2nd", [this]()
		{
			const auto Played = FSaveNeglectFarm({ TEXT("F") });
			Played.Nights(3);
			TestEq(*this, TEXT("Reverted on night 3"), Played.TypeAt(FarmTile), ETileType::Dirt);
			Played.Nights(3);
			const auto* Save = Played.Capture();

			const auto Fresh = FSaveNeglectFarm({ TEXT("F") });
			Fresh.Save->Apply(*Save);
			Fresh.Nights(1);
			TestEq(*this, TEXT("Still dirt after 1 more night"), Fresh.TypeAt(FarmTile), ETileType::Dirt);
			Fresh.Nights(1);
			TestEq(*this, TEXT("Grass after the 2nd"), Fresh.TypeAt(FarmTile), ETileType::Grass);
		});

		It("replaces today's count when the save is loaded into the same farm", [this]()
		{
			const auto Farm = FSaveNeglectFarm({ TEXT("F") });
			Farm.Nights(1);
			const auto* Save = Farm.Capture();
			Farm.Nights(1);  // the farm is now 2 nights in; the save holds 1

			Farm.Save->Apply(*Save);
			Farm.Nights(1);
			TestEq(*this, TEXT("Still farmland after 1 more night"), Farm.TypeAt(FarmTile), ETileType::Farmland);
			Farm.Nights(1);
			TestEq(*this, TEXT("Dirt after the 2nd"), Farm.TypeAt(FarmTile), ETileType::Dirt);
		});

		It("keeps the dirt count of generated dirt tilled and reverted: grass after 5 more nights", [this]()
		{
			const auto Played = FSaveNeglectFarm({ TEXT("D") });
			Played.Till(FarmTile);
			Played.Nights(3);
			TestEq(*this, TEXT("Dirt again on night 3"), Played.TypeAt(FarmTile), ETileType::Dirt);
			const auto* Save = Played.Capture();

			const auto Fresh = FSaveNeglectFarm({ TEXT("D") });
			Fresh.Save->Apply(*Save);
			for (int32 Night = 1; Night <= 5; ++Night)
			{
				Fresh.Nights(1);
				const auto Expected = Night < 5 ? ETileType::Dirt : ETileType::Grass;
				TestEq(*this, *FString::Printf(TEXT("Night %d"), Night), Fresh.TypeAt(FarmTile), Expected);
			}
		});

		It("loads a save with no counts, and the counts start from zero", [this]()
		{
			const auto Played = FSaveNeglectFarm({ TEXT("F") });
			Played.Nights(2);
			auto* Save = Played.Capture();
			Save->Neglect.Reset();  // what a save made before the counts existed looks like

			const auto Fresh = FSaveNeglectFarm({ TEXT("F") });
			Fresh.Save->Apply(*Save);
			Fresh.Nights(2);
			TestEq(*this, TEXT("Still farmland after 2 more nights"), Fresh.TypeAt(FarmTile), ETileType::Farmland);
			Fresh.Nights(1);
			TestEq(*this, TEXT("Dirt on the 3rd"), Fresh.TypeAt(FarmTile), ETileType::Dirt);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
