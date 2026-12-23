// Weeds on untended farmland: worked out from the neglect counts, so they follow reverting and saving. What they
// take from the crops beside them, and how the farmer clears them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CraftBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerTestWorld.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmlandRevert.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"
#include "WeedRules.h"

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
		// Neglected for as many nights as weeds need, with no night passing.
		void GrowWeeds(TConstArrayView<FIntPoint> InTiles) const
		{
			TMap<FIntPoint, FarmlandRevert::FNeglectedTile> Tracked;
			for (const auto& Tile : InTiles) Tracked.Add(Tile, { EFarmlandRevertStage::Farmland, FarmlandRevert::GetNightsToWeeds() });
			Revert->SetTracked(Tracked);
		}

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

		It("can be pulled for 3 days before the field turns to dirt", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(1);
			for (int32 Day = 0; Day < 3; ++Day)
			{
				Farm.Nights(1);
				TestTrue(TEXT("Weeds"), Farm.HasWeeds());
				TestEq(*this, TEXT("Still a field"), Farm.Type(), ETileType::Farmland);
			}
			Farm.Nights(1);
			TestEq(*this, TEXT("Then dirt"), Farm.Type(), ETileType::Dirt);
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
			Farm.Nights(5);
			TestEq(*this, TEXT("Dirt on night 5"), Farm.Type(), ETileType::Dirt);
			TestTrue(TEXT("Weeds on the dirt"), Farm.HasWeeds());
			Farm.Nights(4);
			TestTrue(TEXT("Still weeds on night 9"), Farm.HasWeeds());
			Farm.Nights(1);
			TestEq(*this, TEXT("Grass on night 10"), Farm.Type(), ETileType::Grass);
			TestFalse(TEXT("No weeds on grass"), Farm.HasWeeds());
		});

		It("are gone as soon as the dirt is tilled again", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(5);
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

		It("are not under something that stands there", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(2);
			Farm.Tiles->MutateTile(WeedTile, FTileMutation().SetFlag(ETileFlags::Occupied, true), FTileChangeContext());
			TestFalse(TEXT("With a fence"), Farm.HasWeeds());
			TestEqual(TEXT("None listed"), Farm.Revert->GetWeedyTiles().Num(), 0);
		});

		It("are pulled off farmland, and the count starts again", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			TestFalse(TEXT("Nothing to pull"), Farm.Revert->ClearWeeds(WeedTile));
			Farm.Nights(2);
			TestTrue(TEXT("Pulled"), Farm.Revert->ClearWeeds(WeedTile));
			TestFalse(TEXT("Gone"), Farm.HasWeeds());
			Farm.Nights(1);
			TestFalse(TEXT("1 night later"), Farm.HasWeeds());
			Farm.Nights(1);
			TestTrue(TEXT("Back after 2"), Farm.HasWeeds());
		});

		It("are not pulled off dirt, which still turns to grass", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("F"));
			Farm.Nights(5);
			TestFalse(TEXT("Refused"), Farm.Revert->ClearWeeds(WeedTile));
			TestTrue(TEXT("Still weeds"), Farm.HasWeeds());
			Farm.Nights(5);
			TestEq(*this, TEXT("Grass"), Farm.Type(), ETileType::Grass);
		});

		It("say when they change", [this]()
		{
			const auto Farm = FWeedFarm(TEXT("FF"));
			int32 Changes = 0;
			Farm.Revert->OnWeedsChanged.AddLambda([&Changes]() { ++Changes; });
			const FIntPoint Both[] = { WeedTile, FIntPoint(1, 0) };

			Farm.GrowWeeds(Both);
			TestEqual(TEXT("Loaded"), Changes, 1);
			Farm.Revert->ClearWeeds(WeedTile);
			TestEqual(TEXT("Pulled"), Changes, 2);
			Farm.Tiles->MutateTile(WeedTile, FTileMutation().SetWater(10), FTileChangeContext());
			TestEqual(TEXT("Not for a tile without a count"), Changes, 2);
			Farm.Crops->Plant(FIntPoint(1, 0), *GetDefault<UCropType>());
			TestEqual(TEXT("Planted over"), Changes, 3);
		});
	});

	Describe("Weeds beside a crop", [this]()
	{
		It("take more the more there are, up to a limit", [this]()
		{
			TestEqual(TEXT("None: water"), WeedRules::GetDrain(0).Water, 0);
			TestEqual(TEXT("None: fertility"), WeedRules::GetDrain(0).Fertility, 0);
			TestEqual(TEXT("One: water"), WeedRules::GetDrain(1).Water, 3);
			TestEqual(TEXT("One: fertility"), WeedRules::GetDrain(1).Fertility, 1);
			TestEqual(TEXT("Three: water"), WeedRules::GetDrain(3).Water, 9);
			TestEqual(TEXT("All eight: water"), WeedRules::GetDrain(8).Water, 12);
			TestEqual(TEXT("All eight: fertility"), WeedRules::GetDrain(8).Fertility, 2);
		});

		It("take water and fertility from the next tile, not from two away", [this]()
		{
			// The same field twice: weeds at the left end of one.
			const FIntPoint Near(1, 0);
			const FIntPoint Far(2, 0);
			const FIntPoint WeedTiles[] = { WeedTile };
			const auto Clean = FWeedFarm(TEXT("FFF"));
			const auto Weedy = FWeedFarm(TEXT("FFF"));
			Weedy.GrowWeeds(WeedTiles);
			for (const auto* Farm : { &Clean, &Weedy })
			{
				for (const auto& Tile : { Near, Far })
				{
					Farm->Tiles->MutateTile(Tile, FTileMutation().SetWater(60).SetFertility(50), FTileChangeContext());
					Farm->Crops->Plant(Tile, *GetDefault<UCropType>());
				}
				Farm->Nights(1);
			}

			const auto& Expected = Clean.Tiles->GetGrid();
			const auto& Got = Weedy.Tiles->GetGrid();
			TestEqual(TEXT("Water beside"), static_cast<int32>(Got.GetTile(Near).Water), Expected.GetTile(Near).Water - 3);
			TestEqual(TEXT("Fertility beside"), static_cast<int32>(Got.GetTile(Near).Fertility), Expected.GetTile(Near).Fertility - 1);
			TestEqual(TEXT("Water two away"), static_cast<int32>(Got.GetTile(Far).Water), static_cast<int32>(Expected.GetTile(Far).Water));
			TestEqual(TEXT("Fertility two away"), static_cast<int32>(Got.GetTile(Far).Fertility), static_cast<int32>(Expected.GetTile(Far).Fertility));
			TestEqual(TEXT("The crop keeps its health"), static_cast<int32>(Weedy.Crops->FindCrop(Near)->State.Health), 100);
		});

		It("never take more than there is", [this]()
		{
			const FIntPoint Near(1, 0);
			const FIntPoint WeedTiles[] = { WeedTile };
			const auto Farm = FWeedFarm(TEXT("FF"));
			Farm.GrowWeeds(WeedTiles);
			Farm.Tiles->MutateTile(Near, FTileMutation().SetWater(1).SetFertility(0), FTileChangeContext());
			Farm.Crops->Plant(Near, *GetDefault<UCropType>());
			Farm.Nights(1);
			TestEqual(TEXT("Water"), static_cast<int32>(Farm.Tiles->GetGrid().GetTile(Near).Water), 0);
			TestEqual(TEXT("Fertility"), static_cast<int32>(Farm.Tiles->GetGrid().GetTile(Near).Fertility), 0);
		});
	});

	Describe("Clearing weeds", [this]()
	{
		using TileFarming::EFarmAction;

		It("is for the hand and the hoe, before planting", [this]()
		{
			FTileData Field;
			Field.Type = ETileType::Farmland;
			TileFarming::FFarmActionInput Input;
			Input.bHasSeed = true;
			TestEq(*this, TEXT("No weeds"), FarmTools::ActionFor(EFarmTool::Hand, Field, Input), EFarmAction::None);
			Input.bHasWeeds = true;
			TestEq(*this, TEXT("Hand"), FarmTools::ActionFor(EFarmTool::Hand, Field, Input), EFarmAction::ClearWeeds);
			TestEq(*this, TEXT("Hoe"), FarmTools::ActionFor(EFarmTool::Hoe, Field, Input), EFarmAction::ClearWeeds);
			TestEq(*this, TEXT("Seeds go in all the same"), FarmTools::ActionFor(EFarmTool::Seeds, Field, Input), EFarmAction::Plant);
			TestEq(*this, TEXT("A tap"), TileFarming::ChooseAction(Field, Input), EFarmAction::ClearWeeds);

			Field.Type = ETileType::Dirt;
			TestEq(*this, TEXT("Hand on dirt"), FarmTools::ActionFor(EFarmTool::Hand, Field, Input), EFarmAction::None);
			TestEq(*this, TEXT("Hoe on dirt"), FarmTools::ActionFor(EFarmTool::Hoe, Field, Input), EFarmAction::Till);
		});

		It("costs the farmer a harvest's energy and leaves the field", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Fields = Test.World->GetSubsystem<UFarmlandRevertSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("F") }));
			TMap<FIntPoint, FarmlandRevert::FNeglectedTile> Tracked;
			Tracked.Add(WeedTile, { EFarmlandRevertStage::Farmland, FarmlandRevert::GetNightsToWeeds() });
			Fields->SetTracked(Tracked);

			const auto Hoe = FFarmToolSlot::MakeTool(EFarmTool::Hoe);
			const float Before = Test.Farmer->GetEnergy();
			TestTrue(TEXT("Done"), Test.Farmer->DoFarmAction(EFarmAction::ClearWeeds, WeedTile, Hoe).bDone);
			TestFalse(TEXT("No weeds"), Fields->HasWeeds(WeedTile));
			TestEq(*this, TEXT("Still a field"), Tiles->GetGrid().GetTile(WeedTile).Type, ETileType::Farmland);
			TestEqual(TEXT("Energy"), Test.Farmer->GetEnergy(), Before - Test.Farmer->GetEnergyCost(EFarmAction::Harvest));
			TestFalse(TEXT("Not twice"), Test.Farmer->DoFarmAction(EFarmAction::ClearWeeds, WeedTile, Hoe).bDone);
		});

		It("gives a compost for about one tile in three", [this]()
		{
			int32 Given = 0;
			int32 OtherDay = 0;
			for (int32 Y = 0; Y < 60; ++Y)
			{
				for (int32 X = 0; X < 50; ++X)
				{
					const auto bGives = WeedRules::GivesCompost(7, 12, FIntPoint(X, Y));
					Given += bGives ? 1 : 0;
					OtherDay += bGives != WeedRules::GivesCompost(7, 13, FIntPoint(X, Y)) ? 1 : 0;
				}
			}
			TestTrue(TEXT("About 1000 of 3000"), Given > 850 && Given < 1150);
			TestTrue(TEXT("Another day, other tiles"), OtherDay > 500);
		});

		It("puts the compost in the backpack", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Fields = Test.World->GetSubsystem<UFarmlandRevertSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("FFFFFFFFFFFF") }));
			TMap<FIntPoint, FarmlandRevert::FNeglectedTile> Tracked;
			for (int32 X = 0; X < 12; ++X) Tracked.Add(FIntPoint(X, 0), { EFarmlandRevertStage::Farmland, FarmlandRevert::GetNightsToWeeds() });
			Fields->SetTracked(Tracked);

			const auto* Weather = Test.World->GetSubsystem<UWeatherSubsystem>();
			const int32 Seed = Weather && Weather->HasSeed() ? Weather->GetSeed() : 0;
			const int32 Day = Test.World->GetSubsystem<UDayCycleSubsystem>()->GetDay();
			const auto Compost = FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::CompostId));
			int32 Expected = 0;
			for (int32 X = 0; X < 12; ++X)
			{
				const FIntPoint Tile(X, 0);
				const int32 Yield = WeedRules::GivesCompost(Seed, Day, Tile) ? 1 : 0;
				Expected += Yield;
				const auto Result = Test.Farmer->DoFarmAction(EFarmAction::ClearWeeds, Tile, FFarmToolSlot::MakeTool(EFarmTool::Hand));
				TestTrue(TEXT("Pulled"), Result.bDone);
				TestEqual(TEXT("Told"), Result.Yield, Yield);
			}
			TestTrue(TEXT("Some give it, some do not"), Expected > 0 && Expected < 12);
			TestEqual(TEXT("Carried"), Test.Farmer->GetInventory().Count(Compost), Expected);
		});
	});
}

#endif
