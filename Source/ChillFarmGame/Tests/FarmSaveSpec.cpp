// Specs for saving and loading the farm: what a save holds, putting it back on a fresh or a played
// map, refusing saves from another seed (a changed generator: see FarmSaveMigrationSpec), and the round trip through the save game serializer.
// No world needed: subsystems are created on their own and bound to each other by hand.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace FarmSaveSpecPrivate
{
	// A tile world with crops, a day cycle and the save system, wired the way a real world wires them.
	struct FSaveTestFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UDayCycleSubsystem* Days = nullptr;
		UFarmSaveSubsystem* Save = nullptr;

		explicit FSaveTestFarm(std::initializer_list<const TCHAR*> InRows)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid(InRows));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops);
			Save = NewObject<UFarmSaveSubsystem>();
			Save->Bind(*Tiles, *Crops, Days);
		}

		void Water(const FIntPoint& InTile) const
		{
			Play(InTile, TileFarming::MakeWater(Tile(InTile), 40));
		}

		void Play(const FIntPoint& InTile, const FTileMutation& InMutation) const
		{
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Tiles->MutateTile(InTile, InMutation, Context);
		}

		const FTileData& Tile(const FIntPoint& InTile) const { return Tiles->GetGrid().GetTile(InTile); }

		UFarmSaveGame* Capture() const
		{
			auto* Result = NewObject<UFarmSaveGame>();
			Save->Capture(*Result);
			return Result;
		}
	};

	// The placeholder crop: a class default object, so it resolves from its path like a real asset would.
	const UCropType& SeedCrop() { return *GetDefault<UCropType>(); }

	TArray<uint8> ReadFile(const FString& InSlot)
	{
		TArray<uint8> File;
		UGameplayStatics::LoadDataFromSlot(File, InSlot, 0);
		return File;
	}
}

using namespace FarmSaveSpecPrivate;


BEGIN_DEFINE_SPEC(FFarmSaveSpec, "ChillFarmGame.Farming.Save", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmSaveSpec)

void FFarmSaveSpec::Define()
{
	Describe("Capture", [this]()
	{
		It("holds the tiles gameplay changed, as they are now", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("GGG") });
			Farm.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Farm.Water(FIntPoint(0, 0));

			const auto* Save = Farm.Capture();
			if (TestEq(*this, TEXT("Saved tiles"), Save->Tiles.Num(), 1))
			{
				TestEq(*this, TEXT("Where"), Save->Tiles[0].Coordinates, FIntPoint(0, 0));
				TestTrue(TEXT("Tile as it is now"), Save->Tiles[0].Tile == Farm.Tile(FIntPoint(0, 0)));
				TestEq(*this, TEXT("Surface as generated"), Save->Tiles[0].Generated.Type, ETileType::Grass);
			}
			TestEq(*this, TEXT("Map size"), Save->MapSize, FIntPoint(3, 1));
			TestEq(*this, TEXT("Map hash"), Save->MapHash, UFarmSaveSubsystem::HashTiles(MakeGrid({ TEXT("GGG") }).GetTiles()));
		});

		It("leaves out tiles that are back to their generated value", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("FG") });
			Farm.Water(FIntPoint(0, 0));
			TestEq(*this, TEXT("Watered"), Farm.Save->NumChangedTiles(), 1);

			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Water remains"), Farm.Save->NumChangedTiles(), 1);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Still damp"), Farm.Save->NumChangedTiles(), 1);
			Farm.Days->StartNextDay();
			TestEq(*this, TEXT("Dried overnight"), Farm.Save->NumChangedTiles(), 0);
			TestEq(*this, TEXT("Nothing to save"), Farm.Capture()->Tiles.Num(), 0);
		});

		It("ignores generation changes and forgets everything with a new map", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("GG") });

			FTileChange Generated;
			Generated.Coordinates = FIntPoint(1, 0);
			Generated.Context.Source = ETileMutationSource::WorldGeneration;
			Farm.Tiles->NotifyExternalChange(Generated);
			TestEq(*this, TEXT("Generation is not saved"), Farm.Save->NumChangedTiles(), 0);

			Farm.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Farm.Tiles->SetGrid(MakeGrid({ TEXT("GG") }));
			TestEq(*this, TEXT("A new map has no changes"), Farm.Save->NumChangedTiles(), 0);
		});

		It("holds the crops and the day", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("FF") });
			Farm.Crops->Plant(FIntPoint(1, 0), SeedCrop());
			Farm.Water(FIntPoint(1, 0));
			Farm.Days->StartNextDay();

			const auto* Save = Farm.Capture();
			if (TestEq(*this, TEXT("Saved crops"), Save->Crops.Num(), 1))
			{
				TestEq(*this, TEXT("Where"), Save->Crops[0].Coordinates, FIntPoint(1, 0));
				TestEq(*this, TEXT("Type path"), Save->Crops[0].Type, FSoftObjectPath(&SeedCrop()));
				TestTrue(TEXT("Growth"), Save->Crops[0].State == Farm.Crops->FindCrop(FIntPoint(1, 0))->State);
			}
			TestEq(*this, TEXT("Day"), Save->Day, 2);
		});
	});

	Describe("Apply", [this]()
	{
		It("puts a save onto a freshly generated map", [this]()
		{
			const auto Played = FSaveTestFarm({ TEXT("GGG") });
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Played.Play(FIntPoint(1, 0), TileFarming::MakeTill());
			Played.Crops->Plant(FIntPoint(0, 0), SeedCrop());
			Played.Water(FIntPoint(0, 0));
			Played.Days->StartNextDay();
			Played.Water(FIntPoint(1, 0));
			const auto* Save = Played.Capture();

			const auto Fresh = FSaveTestFarm({ TEXT("GGG") });
			TArray<FIntPoint> Redrawn;
			int32 VisualEvents = 0;
			Fresh.Tiles->OnTilesChanged.AddLambda([&](TConstArrayView<FIntPoint> InTiles) { ++VisualEvents; Redrawn.Append(InTiles.GetData(), InTiles.Num()); });

			FString Error;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, &Error));
			TestEq(*this, TEXT("No error"), Error, FString());

			for (int32 X = 0; X < 3; ++X)
			{
				TestTrue(*FString::Printf(TEXT("Tile %d"), X), Fresh.Tile(FIntPoint(X, 0)) == Played.Tile(FIntPoint(X, 0)));
			}
			TestEq(*this, TEXT("Tiles redrawn in one go"), VisualEvents, 1);
			TestEq(*this, TEXT("Redrawn tiles"), Redrawn.Num(), 2);

			const auto* Crop = Fresh.Crops->FindCrop(FIntPoint(0, 0));
			if (TestNotNull(TEXT("Crop"), Crop))
			{
				TestTrue(TEXT("Crop type"), Crop->Type == &SeedCrop());
				TestTrue(TEXT("Crop growth"), Crop->State == Played.Crops->FindCrop(FIntPoint(0, 0))->State);
			}
			TestEq(*this, TEXT("Crops"), Fresh.Crops->NumCrops(), 1);
			TestEq(*this, TEXT("Day"), Fresh.Days->GetDay(), 2);

			TestEq(*this, TEXT("The loaded farm saves the same again"), Fresh.Capture()->Tiles.Num(), Save->Tiles.Num());
		});

		It("undoes what happened since the save when loading in the middle of play", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("GGG") });
			Farm.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			const auto* Save = Farm.Capture();
			const auto Generated = Farm.Tile(FIntPoint(2, 0));

			Farm.Play(FIntPoint(2, 0), TileFarming::MakeTill());
			Farm.Crops->Plant(FIntPoint(2, 0), SeedCrop());
			Farm.Crops->Plant(FIntPoint(0, 0), SeedCrop());
			Farm.Days->StartNextDay();

			TestTrue(TEXT("Applied"), Farm.Save->Apply(*Save));
			TestTrue(TEXT("Tile tilled later is back to generated"), Farm.Tile(FIntPoint(2, 0)) == Generated);
			TestEq(*this, TEXT("Tile tilled before the save stays farmland"), Farm.Tile(FIntPoint(0, 0)).Type, ETileType::Farmland);
			TestEq(*this, TEXT("Crops planted later are gone"), Farm.Crops->NumCrops(), 0);
			TestEq(*this, TEXT("Day"), Farm.Days->GetDay(), 1);
		});

		It("refuses a save from another map or a newer game, and changes nothing", [this]()
		{
			const auto Other = FSaveTestFarm({ TEXT("GGW") });
			Other.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			auto* OtherSave = Other.Capture();
			// Farms without a generator have seed 0. The same seed would be a changed generator (FarmSaveMigrationSpec).
			OtherSave->WorldSeed = 7;

			const auto Farm = FSaveTestFarm({ TEXT("GGG") });
			Farm.Play(FIntPoint(1, 0), TileFarming::MakeTill());
			const auto Before = Farm.Tile(FIntPoint(0, 0));

			FString Error;
			TestFalse(TEXT("Another map"), Farm.Save->Apply(*OtherSave, &Error));
			TestFalse(TEXT("Says why"), Error.IsEmpty());
			TestTrue(TEXT("Untouched"), Farm.Tile(FIntPoint(0, 0)) == Before);
			TestEq(*this, TEXT("Own change kept"), Farm.Tile(FIntPoint(1, 0)).Type, ETileType::Farmland);

			auto* Newer = Farm.Capture();
			Newer->Version = UFarmSaveGame::CurrentVersion + 1;
			TestFalse(TEXT("Newer version"), Farm.Save->Apply(*Newer));
		});

		It("keeps saved crops whose stages no longer exist inside the type", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("F") });
			auto* Save = Farm.Capture();
			FSavedCrop& Crop = Save->Crops.AddDefaulted_GetRef();
			Crop.Coordinates = FIntPoint(0, 0);
			Crop.Type = FSoftObjectPath(&SeedCrop());
			Crop.State.Stage = 200;
			Crop.State.DaysInStage = 5;

			TestTrue(TEXT("Applied"), Farm.Save->Apply(*Save));
			const auto* Restored = Farm.Crops->FindCrop(FIntPoint(0, 0));
			if (!TestNotNull(TEXT("Crop"), Restored)) return;

			TestEq(*this, TEXT("Clamped to the last stage"), static_cast<int32>(Restored->State.Stage), SeedCrop().GetLastStage());
			TestEq(*this, TEXT("Days reset"), Restored->State.DaysInStage, static_cast<uint8>(0));
		});
	});

	Describe("Serialization", [this]()
	{
		It("survives the save game serializer", [this]()
		{
			const auto Farm = FSaveTestFarm({ TEXT("GG") });
			Farm.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Farm.Crops->Plant(FIntPoint(0, 0), SeedCrop());
			auto* Save = Farm.Capture();
			Save->WorldSeed = 42;
			Save->bHasPlayer = true;
			Save->PlayerTransform = FTransform(FVector(1.0, 2.0, 3.0));

			TArray<uint8> Bytes;
			TestTrue(TEXT("Written"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;

			TestEq(*this, TEXT("Seed"), Loaded->WorldSeed, 42);
			TestEq(*this, TEXT("Hash"), Loaded->MapHash, Save->MapHash);
			TestEq(*this, TEXT("Tiles"), Loaded->Tiles.Num(), 1);
			TestTrue(TEXT("Tile values"), Loaded->Tiles.Num() == 1 && Loaded->Tiles[0].Tile == Save->Tiles[0].Tile);
			TestEq(*this, TEXT("Crops"), Loaded->Crops.Num(), 1);
			TestTrue(TEXT("Player"), Loaded->bHasPlayer && Loaded->PlayerTransform.GetLocation().Equals(FVector(1.0, 2.0, 3.0)));

			const auto Fresh = FSaveTestFarm({ TEXT("GG") });
			TestTrue(TEXT("Applies after the round trip"), Fresh.Save->Apply(*Loaded));
			TestTrue(TEXT("Crop back"), Fresh.Crops->HasCrop(FIntPoint(0, 0)));
		});
	});

	Describe("A slot that holds another farm", [this]()
	{
		It("keeps that farm byte for byte, once, before a new farm replaces it", [this]()
		{
			const FString Slot(TEXT("SpecReplacedFarm"));
			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			const auto Old = FSaveTestFarm({ TEXT("GG") });
			Old.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			TestTrue(TEXT("Old farm saved"), Old.Save->SaveToSlot(Slot));
			const auto Before = ReadFile(Slot);
			const auto Kept = UFarmSaveSubsystem::GetReplacedSlot(Slot, Before);
			UGameplayStatics::DeleteGameInSlot(Kept, 0);

			const auto New = FSaveTestFarm({ TEXT("GG") });
			TestTrue(TEXT("New farm saved"), New.Save->SaveToSlot(Slot));
			TestTrue(TEXT("The same bytes"), Before.Num() > 0 && ReadFile(Kept) == Before);
			const auto Mine = ReadFile(Slot);
			TestTrue(TEXT("The new farm is in the slot"), Mine.Num() > 0 && Mine != Before);

			New.Play(FIntPoint(1, 0), TileFarming::MakeTill());
			TestTrue(TEXT("The next morning saved"), New.Save->SaveToSlot(Slot));
			TestFalse(TEXT("No copy of the farm itself"),
				UGameplayStatics::DoesSaveGameExist(UFarmSaveSubsystem::GetReplacedSlot(Slot, Mine), 0));

			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			UGameplayStatics::DeleteGameInSlot(Kept, 0);
		});

		It("makes no copy when the farm was loaded from the slot, and one again after a new map", [this]()
		{
			const FString Slot(TEXT("SpecContinuedFarm"));
			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			const auto Old = FSaveTestFarm({ TEXT("GG") });
			Old.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			TestTrue(TEXT("Saved"), Old.Save->SaveToSlot(Slot));
			const auto Kept = UFarmSaveSubsystem::GetReplacedSlot(Slot, ReadFile(Slot));
			UGameplayStatics::DeleteGameInSlot(Kept, 0);

			const auto Now = FSaveTestFarm({ TEXT("GG") });
			TestTrue(TEXT("Loaded"), Now.Save->LoadFromSlot(Slot));
			Now.Play(FIntPoint(1, 0), TileFarming::MakeTill());
			TestTrue(TEXT("Saved again"), Now.Save->SaveToSlot(Slot));
			TestFalse(TEXT("No copy"), UGameplayStatics::DoesSaveGameExist(Kept, 0));

			const auto Continued = ReadFile(Slot);
			const auto KeptLater = UFarmSaveSubsystem::GetReplacedSlot(Slot, Continued);
			UGameplayStatics::DeleteGameInSlot(KeptLater, 0);
			Now.Tiles->SetGrid(MakeGrid({ TEXT("GG") }));
			TestTrue(TEXT("Saved on the new map"), Now.Save->SaveToSlot(Slot));
			TestTrue(TEXT("Kept"), Continued.Num() > 0 && ReadFile(KeptLater) == Continued);

			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			UGameplayStatics::DeleteGameInSlot(KeptLater, 0);
		});

		It("keeps the farm in the slot when its load was refused", [this]()
		{
			const FString Slot(TEXT("SpecRefusedFarm"));
			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			auto* Other = FSaveTestFarm({ TEXT("GW") }).Capture();
			Other->WorldSeed = 42;
			TestTrue(TEXT("Written"), UGameplayStatics::SaveGameToSlot(Other, Slot, 0));
			const auto Before = ReadFile(Slot);
			const auto Kept = UFarmSaveSubsystem::GetReplacedSlot(Slot, Before);
			UGameplayStatics::DeleteGameInSlot(Kept, 0);

			const auto New = FSaveTestFarm({ TEXT("GG") });
			TestFalse(TEXT("Refused"), New.Save->LoadFromSlot(Slot));
			TestTrue(TEXT("Saved"), New.Save->SaveToSlot(Slot));
			TestTrue(TEXT("Kept"), Before.Num() > 0 && ReadFile(Kept) == Before);

			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			UGameplayStatics::DeleteGameInSlot(Kept, 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
