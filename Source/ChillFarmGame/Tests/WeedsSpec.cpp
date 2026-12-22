// Weeds on untended farmland: worked out from the neglect counts, so they follow reverting and saving.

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

namespace WeedsSpecPrivate
{
	const FIntPoint WeedTile(0, 0);

	struct FWeedFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UFarmlandRevertSubsystem* Revert = nullptr;
		UDayCycleSubsystem* Days = nullptr;
		UFarmSaveSubsystem* Save = nullptr;

		explicit FWeedFarm(const TCHAR* InRow)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid({ InRow }));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Revert = NewObject<UFarmlandRevertSubsystem>();
			Revert->Bind(*Tiles, *Crops);
			Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops, Revert);
			Save = NewObject<UFarmSaveSubsystem>();
			Save->Bind(*Tiles, *Crops, Days, Revert);
		}

		void Nights(int32 InCount) const
		{
			for (int32 Night = 0; Night < InCount; ++Night) Days->StartNextDay();
		}

		bool HasWeeds() const { return Revert->HasWeeds(WeedTile); }
		ETileType Type() const { return Tiles->GetGrid().GetTile(WeedTile).Type; }
	};
}

BEGIN_DEFINE_SPEC(FWeedsSpec, "ChillFarmGame.Farming.Weeds", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWeedsSpec)

void FWeedsSpec::Define()
{
	using namespace WeedsSpecPrivate;

	Describe("Weeds", [this]()
	{
		It("appear after 2 neglected nights, not after 1", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			TestFalse(TEXT("At the start"), Farm.HasWeeds());
			Farm.Nights(1);
			TestFalse(TEXT("After 1 night"), Farm.HasWeeds());
			Farm.Nights(1);
			TestTrue(TEXT("After 2 nights"), Farm.HasWeeds());
		});

		It("go after a watered night and the count starts again", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(2);
			const auto& Tile = Farm.Tiles->GetGrid().GetTile(WeedTile);
			Farm.Tiles->MutateTile(WeedTile, TileFarming::MakeWater(Tile, 40), FTileChangeContext());
			Farm.Nights(1);
			TestFalse(TEXT("After the watered night"), Farm.HasWeeds());
			Farm.Nights(2);
			TestFalse(TEXT("No weeds while the last water evaporates"), Farm.HasWeeds());
			Farm.Nights(1);
			TestFalse(TEXT("1 neglected night later"), Farm.HasWeeds());
			Farm.Nights(1);
			TestTrue(TEXT("2 neglected nights later"), Farm.HasWeeds());
		});

		It("stay on the dirt and are gone on the grass", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(3);
			TestEq(*this, TEXT("Dirt on night 3"), Farm.Type(), ETileType::Dirt);
			TestTrue(TEXT("Weeds on the dirt"), Farm.HasWeeds());
			Farm.Nights(4);
			TestTrue(TEXT("Still weeds on night 7"), Farm.HasWeeds());
			Farm.Nights(1);
			TestEq(*this, TEXT("Grass on night 8"), Farm.Type(), ETileType::Grass);
			TestFalse(TEXT("No weeds on grass"), Farm.HasWeeds());
		});

		It("are gone as soon as the dirt is tilled again", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(3);
			Farm.Tiles->MutateTile(WeedTile, TileFarming::MakeTill(), FTileChangeContext());
			TestFalse(TEXT("Freshly tilled"), Farm.HasWeeds());
		});

		It("are not under a crop that was just planted", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(2);
			Farm.Crops->Plant(WeedTile, *GetDefault<UCropType>());
			TestFalse(TEXT("With a crop"), Farm.HasWeeds());
		});

		It("never grow on dirt that was not farmland", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("D"));
			Farm.Nights(10);
			TestFalse(TEXT("Wild dirt"), Farm.HasWeeds());
		});

		It("come back with a loaded save", [this]()
		{
			const auto Played = FWeedFarm(TEXT("F"));
			Played.Nights(2);
			auto* Saved = NewObject<UFarmSaveGame>();
			Played.Save->Capture(*Saved);

			const auto Fresh = FWeedFarm(TEXT("F"));
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Saved));
			TestTrue(TEXT("Weeds after loading"), Fresh.HasWeeds());
		});

		It("are absent when an older save without counts is loaded", [this]()
		{
			const auto Played = FWeedFarm(TEXT("F"));
			Played.Nights(2);
			auto* Saved = NewObject<UFarmSaveGame>();
			Played.Save->Capture(*Saved);
			Saved->Neglect.Reset();

			const auto Fresh = FWeedFarm(TEXT("F"));
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Saved));
			TestFalse(TEXT("No weeds"), Fresh.HasWeeds());
		});
	});
}

#endif
