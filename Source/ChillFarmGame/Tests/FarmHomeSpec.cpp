// Specs for the home of a farm saved before every farm went to a farm region (D86): it stays where the level puts it,
// the save remembers that, and no other farm is touched.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BiomeTypeDataSet.h"
#include "CropSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPasses.h"
#include "TileFarming.h"
#include "TileGrid.h"
#include "TilesGenerationRuleSet.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"
#include "WorldGenerationVersion.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace FarmHomeSpecPrivate
{
	constexpr int32 MapSide = 512;
	// A farm made by hand has no world, so its seed is 0.
	constexpr int32 Seed = 0;

	// The level's home: no picked site, the PlayerStart in the corner of the map.
	const FFarmHome LevelHome{ FIntPoint::NoneValue, FIntPoint(7, 6) };

	// A map as the game generates it, laid out around the home when one is kept.
	struct FHomeMap
	{
		FTileGrid Grid;
		FIntPoint Home = FIntPoint::NoneValue;
		FIntPoint FarmSite = FIntPoint::NoneValue;
	};

	TOptional<FHomeMap> Generate(const FFarmHome& InKept)
	{
		const auto* Generator = GetDefault<ATileWorldGenerator>();
		const auto* Biomes = LoadObject<UBiomeTypeDataSet>(nullptr,
			TEXT("/Game/ChillFarmGame/GenerationTest/DA_BiomesSet.DA_BiomesSet"));
		auto* Rules = LoadObject<UTilesGenerationRuleSet>(nullptr,
			TEXT("/Game/ChillFarmGame/GenerationTest/TileGenerationRules/DA_Tiles_GenerationRules_Default.DA_Tiles_GenerationRules_Default"));
		if (!Biomes || !Rules) return {};

		auto Layout = Generator->MakeLayout();
		Layout.Size = FIntPoint(MapSide, MapSide);
		auto Grid = FTileGrid(Layout);
		auto Context = FTileGenerationContext(Grid, Seed);
		Context.Biomes = Biomes;
		Context.DefaultRuleSet = Rules;
		Context.FarmSiteSettings = Generator->GetFarmSiteSettings();
		Context.ChosenFarmSite = InKept.Site;
		Context.HomeTile = InKept.IsSet() ? InKept.Start : LevelHome.Start;
		Context.bKeepFarm = InKept.IsSet();
		Context.KeptFields.Append(InKept.Fields);
		if (!TileGeneration::RunPasses(Generator->MakePassList(true), Context)) return {};

		const auto Plot = Context.FindHomePlot();
		if (!Plot.IsSet()) return {};
		return FHomeMap{ Grid, Plot->GetCenter(), Context.ChosenFarmSite };
	}

	struct FHomeFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UFarmSaveSubsystem* Save = nullptr;

		explicit FHomeFarm(const FTileGrid& InGrid)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(FTileGrid(InGrid));
			auto* Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Save = NewObject<UFarmSaveSubsystem>();
			Save->Bind(*Tiles, *Crops, nullptr);
		}

		// Through the serializer, as a slot on disk would.
		const UFarmSaveGame* Capture() const
		{
			auto* Captured = NewObject<UFarmSaveGame>();
			Save->Capture(*Captured);
			TArray<uint8> Bytes;
			if (!UGameplayStatics::SaveGameToMemory(Captured, Bytes)) return nullptr;
			return Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
		}
	};

	UFarmSaveGame* MakeSave(int32 InGenerationVersion)
	{
		auto* Save = NewObject<UFarmSaveGame>();
		Save->WorldSeed = Seed;
		Save->MapSize = FIntPoint(MapSide, MapSide);
		Save->GenerationVersion = InGenerationVersion;
		return Save;
	}

	FFarmHome Pick(const UFarmSaveGame& InSave, int32 InSeed = Seed, int32 InSide = MapSide)
	{
		return UFarmSaveSubsystem::PickKeptHome(InSave, InSeed, FIntPoint(InSide, InSide), LevelHome);
	}
}


BEGIN_DEFINE_SPEC(FFarmHomeSpec, "ChillFarmGame.Farming.SaveMigration.Home", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmHomeSpec)

void FFarmHomeSpec::Define()
{
	using namespace FarmHomeSpecPrivate;

	Describe("The home of a saved farm", [this]()
	{
		It("is the level's for a farm from before farm regions", [this]()
		{
			TestTrue(TEXT("Kept"), Pick(*MakeSave(TileGeneration::RegionalFarmVersion - 1)) == LevelHome);
		});

		It("comes with the fields the farm had", [this]()
		{
			auto* Old = MakeSave(0);
			Old->Tiles.AddDefaulted_GetRef().Coordinates = FIntPoint(9, 7);
			Old->Tiles.Last().Tile.Type = ETileType::Farmland;
			Old->Tiles.AddDefaulted_GetRef().Coordinates = FIntPoint(3, 3);
			Old->Tiles.Last().Tile.Type = ETileType::Dirt;
			const auto Home = Pick(*Old);
			TestTrue(TEXT("The field only"), Home.Fields == TArray<FIntPoint>({ FIntPoint(9, 7) }));
		});

		It("keeps roads off the fields of a kept farm", [this]()
		{
			// A block of fields east and south of the start, where a road would otherwise be free to go.
			auto Kept = LevelHome;
			for (int32 Y = 7; Y <= 8; ++Y) for (int32 X = 9; X <= 21; ++X) Kept.Fields.Add(FIntPoint(X, Y));
			const auto Map = Generate(Kept);
			if (!TestTrue(TEXT("Generated"), Map.IsSet())) return;
			for (const auto& Field : Kept.Fields)
			{
				TestTrue(TEXT("No road"), Map->Grid.GetTile(Field).Type != ETileType::Road);
			}
		});

		It("is left to the map for a farm that went to a farm region", [this]()
		{
			TestFalse(TEXT("Unset"), Pick(*MakeSave(TileGeneration::RegionalFarmVersion)).IsSet());
		});

		It("is not taken from a save that will not load", [this]()
		{
			const auto* Old = MakeSave(0);
			TestFalse(TEXT("Another seed"), Pick(*Old, Seed + 1).IsSet());
			TestFalse(TEXT("Another size"), Pick(*Old, Seed, 2 * MapSide).IsSet());
			TestFalse(TEXT("A newer generator"), Pick(*MakeSave(TileGeneration::WorldVersion + 1)).IsSet());
			auto* Newer = MakeSave(0);
			Newer->Version = UFarmSaveGame::CurrentVersion + 1;
			TestFalse(TEXT("A newer save"), Pick(*Newer).IsSet());
		});

		It("is not taken from a slot that holds something else or nothing", [this]()
		{
			const FString Slot(TEXT("SpecFarmHome"));
			auto* Save = NewObject<UFarmSaveSubsystem>();
			const auto Find = [Save, &Slot]() { return Save->FindKeptHome(Seed, FIntPoint(MapSide, MapSide), LevelHome, Slot); };

			UGameplayStatics::DeleteGameInSlot(Slot, 0);
			TestFalse(TEXT("Empty"), Find().IsSet());
			AddExpectedError(TEXT("could not be read or is not a farm save"), EAutomationExpectedErrorFlags::Contains, 0);
			TestTrue(TEXT("Written"), UGameplayStatics::SaveDataToSlot(TArray<uint8>({ 0, 0, 0, 0 }), Slot, 0));
			TestFalse(TEXT("Unreadable"), Find().IsSet());
			TestTrue(TEXT("Written again"), UGameplayStatics::SaveGameToSlot(MakeSave(0), Slot, 0));
			TestTrue(TEXT("An old farm"), Find() == LevelHome);
			UGameplayStatics::DeleteGameInSlot(Slot, 0);
		});

		It("stays through save and load, on the same map each time", [this]()
		{
			const auto Flat = MakeGrid({ TEXT("GG") });
			auto* Old = MakeSave(TileGeneration::RegionalFarmVersion - 1);

			const auto Kept = Pick(*Old);
			const auto First = Generate(Kept);
			const auto Regional = Generate(FFarmHome());
			if (!TestTrue(TEXT("Generated"), First.IsSet() && Regional.IsSet())) return;
			TestEq(*this, TEXT("Home at the start"), First->Home, LevelHome.Start);
			TestEq(*this, TEXT("No farm site picked"), First->FarmSite, FIntPoint::NoneValue);
			TestTrue(TEXT("A new farm goes to the farm region"), Regional->FarmSite != FIntPoint::NoneValue
				&& Regional->Home != LevelHome.Start);

			const FHomeFarm Loaded(First->Grid);
			Loaded.Save->SetKeptHome(Kept);
			Old->MapHash = Loaded.Save->GetGeneratedMapHash() + 1;
			TestTrue(TEXT("Applied"), Loaded.Save->Apply(*Old));
			const auto* Saved = Loaded.Capture();
			if (!TestNotNull(TEXT("Saved"), Saved)) return;
			TestTrue(TEXT("The save holds the home"), Saved->Home == Kept);
			TestEq(*this, TEXT("Version 6"), Saved->GenerationVersion, TileGeneration::WorldVersion);

			auto Previous = Saved;
			for (int32 Load = 0; Load < 2; ++Load)
			{
				const auto Again = Pick(*Previous);
				TestTrue(TEXT("The same home"), Again == Kept);
				const auto Map = Generate(Again);
				if (!TestTrue(TEXT("Generated again"), Map.IsSet())) return;
				const FHomeFarm Farm(Map->Grid);
				Farm.Save->SetKeptHome(Again);
				FFarmLoadReport Report;
				TestTrue(TEXT("Applied again"), Farm.Save->Apply(*Previous, nullptr, &Report));
				TestFalse(TEXT("No second migration"), Report.bMigrated);
				TestEq(*this, TEXT("Same hash"), Farm.Save->GetGeneratedMapHash(), Previous->MapHash);
				Previous = Farm.Capture();
				if (!TestNotNull(TEXT("Saved again"), Previous)) return;
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
