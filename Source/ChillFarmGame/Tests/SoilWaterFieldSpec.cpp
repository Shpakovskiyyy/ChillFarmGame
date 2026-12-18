// Soil water 1 of 4: the tile carries a Water level 0..100, it survives save and load, and the
// saved map hash stays the one a tile of the old seven bytes produced.

#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "TileWorldSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace SoilWaterFieldSpecPrivate
{
	// A tile world with the save system, wired the way a real world wires them.
	struct FSoilWaterFieldFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UFarmSaveSubsystem* Save = nullptr;

		explicit FSoilWaterFieldFarm(std::initializer_list<const TCHAR*> InRows)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid(InRows));
			auto* Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			auto* Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops);
			Save = NewObject<UFarmSaveSubsystem>();
			Save->Bind(*Tiles, *Crops, Days);
		}
	};

	FTileChangeContext MakeGameplayContext()
	{
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		return Context;
	}
}
using namespace SoilWaterFieldSpecPrivate;


BEGIN_DEFINE_SPEC(FSoilWaterFieldSpec, "ChillFarmGame.Farming.SoilWaterField", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSoilWaterFieldSpec)

void FSoilWaterFieldSpec::Define()
{
	Describe("Water field", [this]()
	{
		It("starts at 0 and takes part in equality and diff", [this]()
		{
			const FTileData Plain;
			TestEq(*this, TEXT("Default tile Water"), Plain.Water, static_cast<uint8>(0));

			FTileData Wet = Plain;
			Wet.Water = 40;
			TestFalse(TEXT("Tiles differing only in Water are not equal"), Plain == Wet);
			TestEq(*this, TEXT("Diff names Water only"), TileData::Diff(Plain, Wet), ETileField::Water);
		});

		It("is set by a mutation", [this]()
		{
			const auto Farm = FSoilWaterFieldFarm({ TEXT("GG") });
			Farm.Tiles->MutateTile(FIntPoint(0, 0), FTileMutation().SetWater(static_cast<uint8>(40)), SoilWaterFieldSpecPrivate::MakeGameplayContext());
			TestEq(*this, TEXT("Water"), Farm.Tiles->GetGrid().GetTile(FIntPoint(0, 0)).Water, static_cast<uint8>(40));
		});
	});

	Describe("Map hash", [this]()
	{
		It("ignores the Water byte and keeps the hash the old seven bytes gave", [this]()
		{
			const FTileGrid Dry = MakeGrid({ TEXT("GG") });
			FTileGrid Wet = MakeGrid({ TEXT("GG") });
			Wet.ApplyMutation(FIntPoint(0, 0), FTileMutation().SetWater(static_cast<uint8>(80)));
			Wet.ApplyMutation(FIntPoint(1, 0), FTileMutation().SetWater(static_cast<uint8>(80)));
			TestEq(*this, TEXT("Water does not change the hash"), UFarmSaveSubsystem::HashTiles(Wet.GetTiles()), UFarmSaveSubsystem::HashTiles(Dry.GetTiles()));

			// The hash is still the CRC of the seven bytes a tile had before Water existed.
			TArray<uint8> Bytes;
			for (const FTileData& Tile : Dry.GetTiles())
			{
				Bytes.Add(static_cast<uint8>(Tile.Type));
				Bytes.Add(static_cast<uint8>(Tile.Biome));
				Bytes.Add(Tile.Height);
				Bytes.Add(Tile.Slope);
				Bytes.Add(Tile.Fertility);
				Bytes.Add(Tile.Moisture);
				Bytes.Add(Tile.Flags);
			}
			TestEq(*this, TEXT("Same as MemCrc32 of the old bytes"), UFarmSaveSubsystem::HashTiles(Dry.GetTiles()), FCrc::MemCrc32(Bytes.GetData(), Bytes.Num()));
		});

		It("is 0 without tiles", [this]()
		{
			const TConstArrayView<FTileData> NoTiles;
			TestEq(*this, TEXT("Empty map"), UFarmSaveSubsystem::HashTiles(NoTiles), static_cast<uint32>(0));
		});
	});

	Describe("IsWet", [this]()
	{
		It("follows the Watered flag, not the Water level", [this]()
		{
			const FTileData Plain;
			TestFalse(TEXT("Default"), Plain.IsWet());

			FTileData Watered = Plain;
			Watered.Flags = static_cast<uint8>(ETileFlags::Watered);
			TestTrue(TEXT("Watered flag"), Watered.IsWet());

			FTileData Occupied = Plain;
			Occupied.Flags = static_cast<uint8>(ETileFlags::Occupied);
			TestFalse(TEXT("Occupied flag"), Occupied.IsWet());

			FTileData WetLevel = Plain;
			WetLevel.Water = 80;
			TestFalse(TEXT("Water level alone"), WetLevel.IsWet());
		});
	});

	Describe("Save", [this]()
	{
		It("keeps a saved Water level through save and load", [this]()
		{
			const auto Played = FSoilWaterFieldFarm({ TEXT("GGG") });
			Played.Tiles->MutateTile(FIntPoint(0, 0), FTileMutation().SetWater(static_cast<uint8>(40)), SoilWaterFieldSpecPrivate::MakeGameplayContext());

			auto* Save = NewObject<UFarmSaveGame>();
			Played.Save->Capture(*Save);

			TArray<uint8> Bytes;
			TestTrue(TEXT("Written"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;

			const auto Fresh = FSoilWaterFieldFarm({ TEXT("GGG") });
			FString Error;
			TestTrue(TEXT("Applied"), Fresh.Save->Apply(*Loaded, &Error));
			TestEq(*this, TEXT("No error"), Error, FString());
			TestEq(*this, TEXT("Water 40 after load"), Fresh.Tiles->GetGrid().GetTile(FIntPoint(0, 0)).Water, static_cast<uint8>(40));
		});
	});
}

#endif
