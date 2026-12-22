// Soil water through the farm action, the weather and the day cycle.
// No world needed: the subsystems are created on their own and bound to each other by hand.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "SoilWater.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

using namespace TileTestUtils;

namespace SoilWaterWiringSpecPrivate
{
	// A row of tiles, its crops and the day cycle that grows them before evaporation.
	struct FSoilWaterFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UDayCycleSubsystem* Days = nullptr;

		explicit FSoilWaterFarm(const TCHAR* InRow)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid({ InRow }));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops);
		}

		void SetSoil(int32 InX, uint8 InWater, uint8 InMoisture) const
		{
			const auto Soil = FTileMutation().SetWater(InWater).SetMoisture(InMoisture);
			Tiles->MutateTile(FIntPoint(InX, 0), Soil, FTileChangeContext());
		}

		int32 WaterAt(int32 InX) const
		{
			return Tiles->GetGrid().GetTile(FIntPoint(InX, 0)).Water;
		}
	};
}


BEGIN_DEFINE_SPEC(FSoilWaterWiringSpec, "ChillFarmGame.Farming.SoilWaterWiring", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSoilWaterWiringSpec)

void FSoilWaterWiringSpec::Define()
{
	using namespace SoilWaterWiringSpecPrivate;

	It("adds each pour to the current level until the field is full", [this]()
	{
		FTileData Tile;
		Tile.Type = ETileType::Farmland;
		TestEq(*this, TEXT("Dry"), Tile.Water, static_cast<uint8>(0));

		for (const int32 Expected : { 40, 80, 100 })
		{
			TestTrue(TEXT("Room for a pour"), TileFarming::CanWater(Tile));
			FTileMutation Mutation;
			FName Step;
			const auto Action = TileFarming::EFarmAction::Water;
			if (!TestTrue(TEXT("Pour"), TileFarming::MakeActionMutation(Action, Tile, Mutation, Step))) return;
			TestEq(*this, TEXT("Changed"), Mutation.ApplyTo(Tile), ETileField::Water);
			TestEq(*this, TEXT("Water after pour"), static_cast<int32>(Tile.Water), Expected);
		}
		TestFalse(TEXT("Full"), TileFarming::CanWater(Tile));
	});

	It("evaporates less water on moist farmland and leaves dry soil dry", [this]()
	{
		const auto Farm = FSoilWaterFarm(TEXT("FFFG"));
		Farm.SetSoil(0, 40, 0);
		Farm.SetSoil(1, 40, 100);
		Farm.SetSoil(2, 0, 0);
		Farm.SetSoil(3, 40, 0);

		Farm.Days->StartNextDay();
		TestEq(*this, TEXT("Moisture 0"), Farm.WaterAt(0), 25);
		TestEq(*this, TEXT("Moisture 100"), Farm.WaterAt(1), 33);
		TestEq(*this, TEXT("Already dry"), Farm.WaterAt(2), 0);
		TestEq(*this, TEXT("No evaporation on grass"), Farm.WaterAt(3), 40);
	});

	It("adds rain once to dry and wet fields and leaves grass alone", [this]()
	{
		const auto Farm = FSoilWaterFarm(TEXT("FFGF"));
		Farm.SetSoil(1, 100, 0);
		Farm.SetSoil(3, 25, 0);

		auto* Weather = NewObject<UWeatherSubsystem>();
		Weather->Bind(*Farm.Tiles, *Farm.Days);
		Weather->SetSeed(1234);
		Weather->Weights = FWeatherWeights{ 0.f, 0.f, 1.f, 0.f, 0.f };
		Farm.Days->RestoreTime(1, 0.95f * UDayCycleSubsystem::GetDayLengthSeconds());
		int32 Batches = 0;
		int32 Changed = 0;
		Farm.Tiles->OnTilesChanged.AddLambda([&](TConstArrayView<FIntPoint> InTiles)
		{
			++Batches;
			Changed += InTiles.Num();
		});
		Weather->Update();
		TestEq(*this, TEXT("Dry field"), Farm.WaterAt(0), 50);
		TestEq(*this, TEXT("Full field"), Farm.WaterAt(1), 100);
		TestEq(*this, TEXT("Grass"), Farm.WaterAt(2), 0);
		TestEq(*this, TEXT("Wet field"), Farm.WaterAt(3), 75);

		Weather->Update();
		TestEq(*this, TEXT("Once per rainy day"), Farm.WaterAt(0), 50);
		TestEq(*this, TEXT("One batch"), Batches, 1);
		TestEq(*this, TEXT("Two changed fields"), Changed, 2);
	});

	It("stops growth in a soaked field and lets it pick up as the water falls", [this]()
	{
		const auto Farm = FSoilWaterFarm(TEXT("F"));
		Farm.SetSoil(0, 100, 0);
		auto* Type = NewObject<UCropType>();
		Type->WaterRange.Min = 40;
		Type->WaterRange.Max = 80;
		Type->Stages[0].Days = 2;
		const auto Tile = FIntPoint(0, 0);
		if (!TestTrue(TEXT("Planted"), Farm.Crops->Plant(Tile, *Type))) return;

		const auto* Crop = Farm.Crops->FindCrop(Tile);
		if (!TestNotNull(TEXT("Crop"), Crop)) return;
		Farm.Days->StartNextDay();
		TestTrue(TEXT("Nothing grew in the first night"), Crop->State.DaysInStage == 0 && Crop->State.Progress == 0);
		TestTrue(TEXT("It did not like it"), Crop->State.Health < 100);
		TestEq(*this, TEXT("After night one"), Farm.WaterAt(0), 85);
		const auto Factor = SoilWater::GetWaterFactor(Farm.WaterAt(0), Type->WaterRange);
		TestEqual(TEXT("Second night factor"), Factor, 0.75f);

		Farm.Days->StartNextDay();
		TestTrue(TEXT("Part of a second night"), Crop->State.DaysInStage == 0 && Crop->State.Progress > 0);
		TestEq(*this, TEXT("After night two"), Farm.WaterAt(0), 70);

		Farm.Days->StartNextDay();
		TestEq(*this, TEXT("A whole night by the third"), Crop->State.DaysInStage, static_cast<uint8>(1));
		TestEq(*this, TEXT("Still in first stage"), Crop->State.Stage, static_cast<uint8>(0));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
