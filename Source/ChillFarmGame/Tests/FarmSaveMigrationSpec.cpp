// Specs for loading a farm after the generator changed (D44): the same seed and size, another map.
// Tiles whose ground is the same come back exactly, the player's work is done again on changed ground
// that allows it, crops without a field come back as seeds, and a save from before the generator had a
// version loads too. No world needed: subsystems are created by hand, so every farm has seed 0.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmSaveGame.h"
#include "FarmSaveMigration.h"
#include "FarmSaveSubsystem.h"
#include "ResourceSubsystem.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "VillageSubsystem.h"
#include "WorldGenerationVersion.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace FarmSaveMigrationSpecPrivate
{
	// A tile world with crops, resources and the save system. The grid is what "generation" made.
	struct FMigrationFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UResourceSubsystem* Resources = nullptr;
		UFarmSaveSubsystem* Save = nullptr;

		// InTrees: tiles that hold a generated resource.
		explicit FMigrationFarm(FTileGrid InGrid, std::initializer_list<FIntPoint> InTrees = {})
		{
			auto* Tree = NewObject<UResourceTypeData>();
			TArray<FTileResource> Placed;
			for (const auto& Tile : InTrees)
			{
				InGrid.ApplyMutation(Tile, FTileMutation().SetFlag(ETileFlags::Occupied, true));
				auto& Resource = Placed.AddDefaulted_GetRef();
				Resource.Tile = Tile;
				Resource.Type = Tree;
			}

			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MoveTemp(InGrid));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Resources = NewObject<UResourceSubsystem>();
			Resources->BindToTileWorld(*Tiles);
			Resources->SetGeneratedResources(Placed);
			Save = NewObject<UFarmSaveSubsystem>();
			Save->Bind(*Tiles, *Crops, nullptr);
		}

		void Play(const FIntPoint& InTile, const FTileMutation& InMutation) const
		{
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Tiles->MutateTile(InTile, InMutation, Context);
		}

		void Clear(const FIntPoint& InTile) const
		{
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			Resources->RemoveResource(InTile, Context);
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
	const UCropType& MigratedCrop() { return *GetDefault<UCropType>(); }

	// What a build from before D44 would have written: no generator version, no generated values. Goes
	// through the serializer, which leaves such fields out, so the load sees them missing.
	const UFarmSaveGame* MakeOldSave(UFarmSaveGame* InSave)
	{
		InSave->GenerationVersion = 0;
		for (auto& Saved : InSave->Tiles) Saved.Generated = FTileData();

		TArray<uint8> Bytes;
		if (!UGameplayStatics::SaveGameToMemory(InSave, Bytes)) return nullptr;
		return Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	}
}


BEGIN_DEFINE_SPEC(FFarmSaveMigrationSpec, "ChillFarmGame.Farming.SaveMigration", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmSaveMigrationSpec)

void FFarmSaveMigrationSpec::Define()
{
	using namespace FarmSaveMigrationSpecPrivate;

	Describe("A changed generator", [this]()
	{
		It("puts saved tiles back exactly where the ground is the same", [this]()
		{
			// The last tile is water now, so the map is another one.
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Played.Crops->Plant(FIntPoint(0, 0), MigratedCrop());
			const auto Field = FIntPoint(0, 0);
			Played.Play(Field, TileFarming::MakeWater(Played.Tile(Field), 40));
			const auto* Save = Played.Capture();
			TestEq(*this, TEXT("Version saved"), Save->GenerationVersion, TileGeneration::WorldVersion);

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GGW") }));
			FFarmLoadReport Report;
			FString Error;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, &Error, &Report));
			TestEq(*this, TEXT("No error"), Error, FString());

			TestTrue(TEXT("Migrated"), Report.bMigrated);
			TestEq(*this, TEXT("Kept"), Report.TilesKept, 1);
			TestEq(*this, TEXT("Redone"), Report.TilesRedone, 0);
			TestEq(*this, TEXT("Dropped"), Report.TilesDropped, 0);
			TestTrue(TEXT("The field"), Fresh.Tile(FIntPoint(0, 0)) == Played.Tile(FIntPoint(0, 0)));
			TestTrue(TEXT("The crop"), Fresh.Crops->HasCrop(FIntPoint(0, 0)));
			TestEq(*this, TEXT("The new water stays"), Fresh.Tile(FIntPoint(2, 0)).Type, ETileType::Water);
		});

		It("does not call a load onto the same map a migration", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			auto* Save = Played.Capture();
			// The generator's version alone does not matter when it still makes the same map.
			Save->GenerationVersion = 0;

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));
			TestFalse(TEXT("Not migrated"), Report.bMigrated);
			TestEq(*this, TEXT("The field"), Fresh.Tile(FIntPoint(0, 0)).Type, ETileType::Farmland);
		});

		It("tills the field again on changed ground, with the new height, fertility and moisture", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("G") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Played.Crops->Plant(FIntPoint(0, 0), MigratedCrop());
			const auto Field = FIntPoint(0, 0);
			Played.Play(Field, TileFarming::MakeWater(Played.Tile(Field), 40));
			const auto* Save = Played.Capture();

			auto Grid = MakeGrid({ TEXT("D") }, EBiomeType::Forest);
			Grid.ApplyMutation(FIntPoint(0, 0), FTileMutation().SetHeight(2).SetFertility(70).SetMoisture(30));
			const auto Fresh = FMigrationFarm(MoveTemp(Grid));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));

			const auto& Tile = Fresh.Tile(FIntPoint(0, 0));
			TestEq(*this, TEXT("Redone"), Report.TilesRedone, 1);
			TestEq(*this, TEXT("Farmland"), Tile.Type, ETileType::Farmland);
			TestEq(*this, TEXT("Still watered"), Tile.Water, static_cast<uint8>(40));
			TestEq(*this, TEXT("New biome"), Tile.Biome, EBiomeType::Forest);
			TestEq(*this, TEXT("New height"), Tile.Height, static_cast<uint8>(2));
			TestEq(*this, TEXT("New fertility"), Tile.Fertility, static_cast<uint8>(70));
			TestEq(*this, TEXT("New moisture"), Tile.Moisture, static_cast<uint8>(30));
			TestTrue(TEXT("The crop"), Fresh.Crops->HasCrop(FIntPoint(0, 0)));
			TestEq(*this, TEXT("No seeds returned"), Report.CropsReturned, 0);
		});

		It("gives back a seed for each crop whose field is gone, and leaves the new ground alone", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGGG") }));
			for (int32 X = 0; X < 4; ++X)
			{
				Played.Play(FIntPoint(X, 0), TileFarming::MakeTill());
				Played.Crops->Plant(FIntPoint(X, 0), MigratedCrop());
			}
			const auto* Save = Played.Capture();

			// Water, a road and rock: only the last field has a place.
			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("WPRG") }));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));

			TestEq(*this, TEXT("Map"), DescribeTypes(Fresh.Tiles->GetGrid()), FString(TEXT("WPRF")));
			TestEq(*this, TEXT("Dropped"), Report.TilesDropped, 3);
			TestEq(*this, TEXT("Crops"), Fresh.Crops->NumCrops(), 1);
			TestEq(*this, TEXT("Crops returned"), Report.CropsReturned, 3);
			TestEq(*this, TEXT("Seeds"), Report.ReturnedSeeds.Count(EItemKind::Seed, &MigratedCrop()), 3);
		});

		It("clears a tree that now grows on a field, and leaves the others", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Played.Crops->Plant(FIntPoint(0, 0), MigratedCrop());
			const auto* Save = Played.Capture();

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GG") }), { FIntPoint(0, 0), FIntPoint(1, 0) });
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save));

			TestTrue(TEXT("The crop"), Fresh.Crops->HasCrop(FIntPoint(0, 0)));
			TestFalse(TEXT("Field not occupied"), Fresh.Tile(FIntPoint(0, 0)).HasFlag(ETileFlags::Occupied));
			TestFalse(TEXT("No tree on the field"), Fresh.Resources->HasResource(FIntPoint(0, 0)));
			TestTrue(TEXT("The other tree stands"), Fresh.Resources->HasResource(FIntPoint(1, 0)));
		});

		It("keeps a cleared resource cleared, on the same ground and on changed ground", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGG") }), { FIntPoint(0, 0), FIntPoint(1, 0) });
			Played.Clear(FIntPoint(0, 0));
			Played.Clear(FIntPoint(1, 0));
			const auto* Save = Played.Capture();

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GSG") }),
				{ FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(2, 0) });
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));

			TestEq(*this, TEXT("Kept"), Report.TilesKept, 1);
			TestEq(*this, TEXT("Redone"), Report.TilesRedone, 1);
			TestFalse(TEXT("Same ground"), Fresh.Resources->HasResource(FIntPoint(0, 0)));
			TestFalse(TEXT("Changed ground"), Fresh.Resources->HasResource(FIntPoint(1, 0)));
			TestEq(*this, TEXT("The new surface stays"), Fresh.Tile(FIntPoint(1, 0)).Type, ETileType::Sand);
			TestTrue(TEXT("A new tree stands"), Fresh.Resources->HasResource(FIntPoint(2, 0)));
		});

		It("puts no field under a village building that stands there now, and gives the seed back", [this]()
		{
			const auto MakeMeadow = [](ETileType InCorner)
			{
				FTileGrid Grid(MakeLayout(40, 40));
				for (int32 Index = 0; Index < Grid.GetLayout().NumTiles(); ++Index)
				{
					Grid.ApplyMutation(Grid.GetLayout().ToTile(Index), FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains));
				}
				Grid.ApplyMutation(FIntPoint(0, 0), FTileMutation().SetType(InCorner));
				return Grid;
			};
			const FIntPoint Well(20, 20);
			const FIntPoint Field(1, 1);

			// Once on another map, once on the same one: the layout code can change without the map.
			for (const auto Corner : { ETileType::Sand, ETileType::Grass })
			{
				const auto Played = FMigrationFarm(MakeMeadow(ETileType::Grass));
				for (const auto& Tile : { Well, Field })
				{
					Played.Play(Tile, TileFarming::MakeTill());
					Played.Crops->Plant(Tile, MigratedCrop());
				}
				const auto* Save = Played.Capture();

				const auto Fresh = FMigrationFarm(MakeMeadow(Corner));
				auto* Villages = NewObject<UVillageSubsystem>();
				Villages->BindToTileWorld(*Fresh.Tiles);
				Villages->BuildPlan(Fresh.Tiles->GetGrid(), { Well }, 1);
				Fresh.Save->SetVillages(Villages);
				TestTrue(TEXT("A well stands there"), Villages->FindBuilding(Well) != nullptr);

				FFarmLoadReport Report;
				TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));
				TestEq(*this, TEXT("Migrated"), Report.bMigrated, Corner == ETileType::Sand);
				TestEq(*this, TEXT("The well's tile"), Fresh.Tile(Well).Type, ETileType::Grass);
				TestTrue(TEXT("Still occupied"), Fresh.Tile(Well).HasFlag(ETileFlags::Occupied));
				TestEq(*this, TEXT("The other field"), Fresh.Tile(Field).Type, ETileType::Farmland);
				TestEq(*this, TEXT("Crops"), Fresh.Crops->NumCrops(), 1);
				TestEq(*this, TEXT("Seeds back"), Report.ReturnedSeeds.Count(EItemKind::Seed, &MigratedCrop()), 1);
				TestEq(*this, TEXT("Buildings are not saved"), Fresh.Capture()->Tiles.Num(), 1);
			}
		});

		It("does not leave the old stations' tiles blocked", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGG") }));
			Played.Play(FIntPoint(0, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Played.Play(FIntPoint(1, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			const auto* Save = Played.Capture();

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GDW") }));
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save));
			TestFalse(TEXT("Same ground"), Fresh.Tile(FIntPoint(0, 0)).HasFlag(ETileFlags::Occupied));
			TestFalse(TEXT("Changed ground"), Fresh.Tile(FIntPoint(1, 0)).HasFlag(ETileFlags::Occupied));
		});

		It("does not count the tiles of stations as lost", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGGG") }));
			Played.Play(FIntPoint(0, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Played.Play(FIntPoint(1, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Played.Play(FIntPoint(2, 0), TileFarming::MakeTill());
			const auto* Save = Played.Capture();

			// Changed ground under the second station, and water under the field.
			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GDWG") }));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));
			TestEq(*this, TEXT("Kept"), Report.TilesKept, 0);
			TestEq(*this, TEXT("Redone"), Report.TilesRedone, 0);
			TestEq(*this, TEXT("Only the field is lost"), Report.TilesDropped, 1);
		});

		It("keeps everything away from the few tiles that differ, as between two builds", [this]()
		{
			// Two trees changed places at the far end. The farm does not touch them.
			const auto Land = { TEXT("GGGGGG"), TEXT("GGGGGG") };
			const FIntPoint Field(0, 0), Felled(1, 0), Kept(2, 0);
			const auto Played = FMigrationFarm(MakeGrid(Land), { Felled, Kept, FIntPoint(4, 1) });
			Played.Play(Field, TileFarming::MakeTill());
			Played.Crops->Plant(Field, MigratedCrop());
			Played.Clear(Felled);
			const auto* Save = Played.Capture();

			const auto Fresh = FMigrationFarm(MakeGrid(Land), { Felled, Kept, FIntPoint(5, 1) });
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Save, nullptr, &Report));
			TestTrue(TEXT("Another map"), Report.bMigrated);
			TestEq(*this, TEXT("Kept"), Report.TilesKept, 2);
			TestEq(*this, TEXT("Dropped"), Report.TilesDropped, 0);
			TestEq(*this, TEXT("Crops back as seeds"), Report.CropsReturned, 0);
			TestTrue(TEXT("The crop"), Fresh.Crops->HasCrop(Field));
			TestFalse(TEXT("The felled tree"), Fresh.Resources->HasResource(Felled));
			TestTrue(TEXT("The other tree"), Fresh.Resources->HasResource(Kept));
		});

		It("puts the player back where the ground still allows it, on its new height", [this]()
		{
			auto Changed = MakeGrid({ TEXT("GWGG") });
			SetHeights(Changed, { TEXT("2000") });
			const auto Fresh = FMigrationFarm(MoveTemp(Changed), { FIntPoint(2, 0) });
			const auto PlaceAt = [&Fresh](const FIntPoint& InTile, bool bInMigrated)
			{
				auto* Save = NewObject<UFarmSaveGame>();
				Save->bHasPlayer = true;
				Save->PlayerTransform = FTransform(FRotator(0.0, 90.0, 0.0), Fresh.Tiles->GetLayout().TileCenter(InTile, 0));
				return Fresh.Save->FindPlayerPlace(*Save, bInMigrated);
			};

			const auto Hill = PlaceAt(FIntPoint(0, 0), true);
			if (TestTrue(TEXT("Dry land"), Hill.IsSet()))
			{
				const auto Ground = Fresh.Tiles->GetLayout().TileCenter(FIntPoint(0, 0), 2);
				TestTrue(TEXT("On the hill"), Hill->GetLocation().Z >= Ground.Z && Hill->GetLocation().Z < Ground.Z + 10.0);
				TestTrue(TEXT("Looks the same way"), FMath::IsNearlyEqual(Hill->Rotator().Yaw, 90.0, 0.01));
			}
			TestFalse(TEXT("Under water"), PlaceAt(FIntPoint(1, 0), true).IsSet());
			TestFalse(TEXT("In a tree"), PlaceAt(FIntPoint(2, 0), true).IsSet());
			TestFalse(TEXT("Off the map"), PlaceAt(FIntPoint(9, 0), true).IsSet());
			TestTrue(TEXT("The same map asks nothing"), PlaceAt(FIntPoint(1, 0), false).IsSet());
			TestFalse(TEXT("A save without a player"), Fresh.Save->FindPlayerPlace(*NewObject<UFarmSaveGame>(), true).IsSet());
		});

		It("keeps a station standing when loading in the middle of play, and undoes the rest", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			Played.Crops->Plant(FIntPoint(0, 0), MigratedCrop());
			const auto* Save = Played.Capture();

			const auto Now = FMigrationFarm(MakeGrid({ TEXT("GGW") }));
			Now.Play(FIntPoint(0, 0), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			Now.Play(FIntPoint(1, 0), TileFarming::MakeTill());
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Now.Save->Apply(*Save, nullptr, &Report));

			TestTrue(TEXT("The station's tile"), Now.Tile(FIntPoint(0, 0)).HasFlag(ETileFlags::Occupied));
			TestEq(*this, TEXT("Not tilled"), Now.Tile(FIntPoint(0, 0)).Type, ETileType::Grass);
			TestEq(*this, TEXT("Tilled since the save"), Now.Tile(FIntPoint(1, 0)).Type, ETileType::Grass);
			TestEq(*this, TEXT("Crop returned"), Report.CropsReturned, 1);
		});

		It("saves the moved farm as one of the new map", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			const auto* Save = Played.Capture();

			const auto Moved = FMigrationFarm(MakeGrid({ TEXT("DGW") }));
			TestTrue(TEXT("Applied"), Moved.Save->Apply(*Save));
			const auto* Again = Moved.Capture();
			TestEq(*this, TEXT("New map"), Again->MapHash, Moved.Save->GetGeneratedMapHash());
			if (TestEq(*this, TEXT("Saved tiles"), Again->Tiles.Num(), 1))
			{
				TestEq(*this, TEXT("New ground"), Again->Tiles[0].Generated.Type, ETileType::Dirt);
			}

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("DGW") }));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied again"), Fresh.Save->Apply(*Again, nullptr, &Report));
			TestFalse(TEXT("Nothing left to migrate"), Report.bMigrated);
			TestEq(*this, TEXT("The field"), Fresh.Tile(FIntPoint(0, 0)).Type, ETileType::Farmland);
		});

		It("refuses a save from a newer generator and changes nothing", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			auto* Save = Played.Capture();
			Save->GenerationVersion = TileGeneration::WorldVersion + 1;

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GW") }));
			FString Error;
			TestFalse(TEXT("Refused"), Fresh.Save->Apply(*Save, &Error));
			TestFalse(TEXT("Says why"), Error.IsEmpty());
			TestEq(*this, TEXT("Untouched"), Fresh.Tile(FIntPoint(0, 0)).Type, ETileType::Grass);
		});
	});

	Describe("A save from before the generator had a version", [this]()
	{
		It("keeps the file of the old farm byte for byte", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			auto* Old = Played.Capture();
			Old->GenerationVersion = 0;

			const FString Slot(TEXT("SpecMigrationBackup"));
			const auto Backup = Slot + FString::Printf(TEXT("_Gen%d_%08x"), Old->GenerationVersion, Old->MapHash);
			UGameplayStatics::DeleteGameInSlot(Backup, 0);
			TArray<uint8> Before, Kept;
			TestTrue(TEXT("Written"), UGameplayStatics::SaveGameToSlot(Old, Slot, 0));
			TestTrue(TEXT("Read"), UGameplayStatics::LoadDataFromSlot(Before, Slot, 0));

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GW") }));
			TestTrue(TEXT("Loaded"), Fresh.Save->LoadFromSlot(Slot));
			TestTrue(TEXT("Kept"), UGameplayStatics::LoadDataFromSlot(Kept, Backup, 0));
			TestTrue(TEXT("The same bytes"), Before.Num() > 0 && Kept == Before);

			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			UGameplayStatics::DeleteGameInSlot(Backup, 0);
		});

		It("loads onto the changed map: fields, crops and cleared trees", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GGGG") }), { FIntPoint(2, 0) });
			for (const auto& Field : { FIntPoint(0, 0), FIntPoint(1, 0) })
			{
				Played.Play(Field, TileFarming::MakeTill());
				Played.Crops->Plant(Field, MigratedCrop());
			}
			Played.Clear(FIntPoint(2, 0));
			const auto* Old = MakeOldSave(Played.Capture());
			if (!TestNotNull(TEXT("Old save"), Old)) return;
			TestEq(*this, TEXT("No version"), Old->GenerationVersion, 0);
			if (!TestEq(*this, TEXT("Saved tiles"), Old->Tiles.Num(), 3)) return;
			TestFalse(TEXT("No generated value"), Old->Tiles[0].Generated.IsGenerated());

			// The second field is under water now. The cleared tile is dirt with a tree on it.
			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GWDG") }), { FIntPoint(2, 0) });
			FFarmLoadReport Report;
			FString Error;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Old, &Error, &Report));
			TestEq(*this, TEXT("No error"), Error, FString());

			TestTrue(TEXT("Migrated"), Report.bMigrated);
			TestEq(*this, TEXT("Map"), DescribeTypes(Fresh.Tiles->GetGrid()), FString(TEXT("FWDG")));
			TestTrue(TEXT("The first crop"), Fresh.Crops->HasCrop(FIntPoint(0, 0)));
			TestEq(*this, TEXT("The second came back as a seed"),
				Report.ReturnedSeeds.Count(EItemKind::Seed, &MigratedCrop()), 1);
			TestFalse(TEXT("The tree stays cleared"), Fresh.Resources->HasResource(FIntPoint(2, 0)));
			TestFalse(TEXT("And its tile free"), Fresh.Tile(FIntPoint(2, 0)).HasFlag(ETileFlags::Occupied));
		});

		It("still loads exactly when the map did not change", [this]()
		{
			const auto Played = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			Played.Play(FIntPoint(0, 0), TileFarming::MakeTill());
			const auto* Old = MakeOldSave(Played.Capture());
			if (!TestNotNull(TEXT("Old save"), Old)) return;

			const auto Fresh = FMigrationFarm(MakeGrid({ TEXT("GG") }));
			FFarmLoadReport Report;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Old, nullptr, &Report));
			TestFalse(TEXT("Not migrated"), Report.bMigrated);
			TestTrue(TEXT("The field"), Fresh.Tile(FIntPoint(0, 0)) == Played.Tile(FIntPoint(0, 0)));
		});
	});

	Describe("CarryTile", [this]()
	{
		It("keeps the bare earth a placed thing left of a field, but not that something stands there", [this]()
		{
			FSavedTile Saved;
			Saved.Generated = MakeGrid({ TEXT("G") }).GetTile(FIntPoint(0, 0));
			Saved.Tile = Saved.Generated;
			Saved.Tile.Type = ETileType::Dirt;
			Saved.Tile.Flags |= static_cast<uint8>(ETileFlags::Occupied);

			FTileData Carried;
			TestTrue(TEXT("Kept"), FarmSaveMigration::CarryTile(Saved, Saved.Generated, Carried) == ETileCarry::Kept);
			TestEq(*this, TEXT("Earth"), Carried.Type, ETileType::Dirt);
			TestFalse(TEXT("Free"), Carried.HasFlag(ETileFlags::Occupied));

			const auto Water = MakeGrid({ TEXT("W") }).GetTile(FIntPoint(0, 0));
			TestTrue(TEXT("Not in water"), FarmSaveMigration::CarryTile(Saved, Water, Carried) == ETileCarry::Dropped);
			TestTrue(TEXT("Left as water"), Carried == Water);
		});

		It("leaves the new ground on a slope, where nothing can be farmed", [this]()
		{
			FSavedTile Saved;
			Saved.Generated.Type = ETileType::Grass;
			Saved.Tile.Type = ETileType::Farmland;
			FTileData Ground;
			Ground.Type = ETileType::Grass;
			Ground.Slope = Corners(ETileCorner::NorthWest | ETileCorner::NorthEast);

			FTileData Result;
			TestTrue(TEXT("Dropped"), FarmSaveMigration::CarryTile(Saved, Ground, Result) == ETileCarry::Dropped);
			TestTrue(TEXT("As generated"), Result == Ground);
		});

		It("keeps the water of a field on new ground", [this]()
		{
			FSavedTile Saved;
			Saved.Generated.Type = ETileType::Grass;
			Saved.Tile.Type = ETileType::Farmland;
			Saved.Tile.Flags = static_cast<uint8>(ETileFlags::Watered);
			Saved.Tile.Water = 40;
			FTileData Ground;
			Ground.Type = ETileType::Dirt;

			FTileData Result;
			TestTrue(TEXT("Redone"), FarmSaveMigration::CarryTile(Saved, Ground, Result) == ETileCarry::Redone);
			TestTrue(TEXT("Legacy bit preserved"), Result.HasFlag(ETileFlags::Watered));
			TestEq(*this, TEXT("Water"), Result.Water, static_cast<uint8>(40));
			Result.Water = 0;
			TestFalse(TEXT("Legacy bit alone does not wet the soil"), Result.IsWet());
		});

		It("keeps a field gone back to dirt as dirt, but takes the new surface where only a tree was cleared", [this]()
		{
			FTileData Ground;
			Ground.Type = ETileType::Grass;
			Ground.Moisture = 50;

			FSavedTile Reverted;
			Reverted.Generated.Type = ETileType::Grass;
			Reverted.Tile.Type = ETileType::Dirt;
			FTileData Result;
			TestTrue(TEXT("Redone"), FarmSaveMigration::CarryTile(Reverted, Ground, Result) == ETileCarry::Redone);
			TestEq(*this, TEXT("Dirt"), Result.Type, ETileType::Dirt);
			TestEq(*this, TEXT("New moisture"), Result.Moisture, static_cast<uint8>(50));

			FSavedTile Cleared;
			Cleared.Generated.Type = ETileType::Dirt;
			Cleared.Generated.Flags = static_cast<uint8>(ETileFlags::Occupied);
			Cleared.Tile.Type = ETileType::Dirt;
			FarmSaveMigration::CarryTile(Cleared, Ground, Result);
			TestEq(*this, TEXT("New surface"), Result.Type, ETileType::Grass);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
