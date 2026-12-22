// Specs for the farming rules (TileFarming) and for a gameplay edit going through the subsystem.
// No world needed: the rules only read tile data, the subsystem is created on its own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SoilWater.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace TileFarmingSpecPrivate
{
	FTileData MakeTile(ETileType InType, ETileFlags InFlags = ETileFlags::None)
	{
		FTileData Tile;
		Tile.Type = InType;
		Tile.Biome = EBiomeType::Plains;
		Tile.Height = 1;
		Tile.Fertility = 42;
		Tile.Moisture = 37;
		Tile.Flags = static_cast<uint8>(InFlags);
		return Tile;
	}
}


BEGIN_DEFINE_SPEC(FTileFarmingSpec, "ChillFarmGame.TileWorld.Farming", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTileFarmingSpec)

void FTileFarmingSpec::Define()
{
	using namespace TileFarmingSpecPrivate;

	Describe("Tilling", [this]()
	{
		It("tills grass and dirt only", [this]()
		{
			TestTrue(TEXT("Grass"), TileFarming::CanTill(MakeTile(ETileType::Grass)));
			TestTrue(TEXT("Dirt"), TileFarming::CanTill(MakeTile(ETileType::Dirt)));
			TestFalse(TEXT("Sand"), TileFarming::CanTill(MakeTile(ETileType::Sand)));
			TestFalse(TEXT("Rock"), TileFarming::CanTill(MakeTile(ETileType::Rock)));
			TestFalse(TEXT("Water"), TileFarming::CanTill(MakeTile(ETileType::Water)));
			TestFalse(TEXT("Already farmland"), TileFarming::CanTill(MakeTile(ETileType::Farmland)));
			TestFalse(TEXT("Not generated"), TileFarming::CanTill(FTileData()));
		});

		It("does not till under something that stands on the tile, or on a slope", [this]()
		{
			TestFalse(TEXT("Occupied grass"), TileFarming::CanTill(MakeTile(ETileType::Grass, ETileFlags::Occupied)));

			auto Slope = MakeTile(ETileType::Grass);
			Slope.Slope = TileData::MakeEdgeSlope(FIntPoint(1, 0));
			TestFalse(TEXT("Grass slope"), TileFarming::CanTill(Slope));

			Slope.Slope = static_cast<uint8>(ETileCorner::SouthWest);
			TestFalse(TEXT("Grass corner"), TileFarming::CanTill(Slope));
		});

		It("turns the tile into farmland and keeps the rest of the land", [this]()
		{
			const auto Before = MakeTile(ETileType::Grass);
			auto After = Before;
			const auto Changed = TileFarming::MakeTill().ApplyTo(After);

			TestEq(*this, TEXT("Changed fields"), Changed, ETileField::Type);
			TestEq(*this, TEXT("Type"), After.Type, ETileType::Farmland);
			TestEq(*this, TEXT("Fertility"), After.Fertility, Before.Fertility);
			TestEq(*this, TEXT("Moisture"), After.Moisture, Before.Moisture);
			TestFalse(TEXT("Not watered by tilling"), After.IsWet());
		});
	});

	Describe("Watering", [this]()
	{
		It("waters only farmland with room for more", [this]()
		{
			TestTrue(TEXT("Dry farmland"), TileFarming::CanWater(MakeTile(ETileType::Farmland)));
			auto Tile = MakeTile(ETileType::Farmland);
			Tile.Water = 99;
			TestTrue(TEXT("Almost full"), TileFarming::CanWater(Tile));
			Tile.Water = 100;
			TestFalse(TEXT("Full farmland"), TileFarming::CanWater(Tile));
			TestFalse(TEXT("Grass"), TileFarming::CanWater(MakeTile(ETileType::Grass)));
			TestFalse(TEXT("Dirt"), TileFarming::CanWater(MakeTile(ETileType::Dirt)));
		});

		It("raises the water level and leaves the natural moisture alone", [this]()
		{
			const auto Before = MakeTile(ETileType::Farmland, ETileFlags::Occupied);
			auto After = Before;
			const auto Changed = TileFarming::MakeWater(Before, 40).ApplyTo(After);

			TestEq(*this, TEXT("Changed fields"), Changed, ETileField::Water);
			TestTrue(TEXT("Watered"), After.IsWet());
			TestTrue(TEXT("Other flags kept"), After.HasFlag(ETileFlags::Occupied));
			TestEq(*this, TEXT("Moisture"), After.Moisture, Before.Moisture);
		});
	});

	Describe("The use action", [this]()
	{
		It("goes through the loop: till, plant, water, then waits, then harvests", [this]()
		{
			using namespace TileFarming;
			auto Tile = MakeTile(ETileType::Dirt);
			FFarmActionInput Input;
			Input.bHasSeed = true;

			TestEq(*this, TEXT("Dirt"), ChooseAction(Tile, Input), EFarmAction::Till);
			MakeTill().ApplyTo(Tile);

			TestEq(*this, TEXT("Empty farmland"), ChooseAction(Tile, Input), EFarmAction::Plant);
			Input.bHasCrop = true;

			TestEq(*this, TEXT("Dry crop"), ChooseAction(Tile, Input), EFarmAction::Water);
			MakeWater(Tile, 40).ApplyTo(Tile);
			TestEq(*this, TEXT("Room for more"), ChooseAction(Tile, Input), EFarmAction::Water);
			MakeWater(Tile, 60).ApplyTo(Tile);

			TestEq(*this, TEXT("Full field"), ChooseAction(Tile, Input), EFarmAction::None);

			Input.bCropRipe = true;
			TestEq(*this, TEXT("Ripe crop on watered land"), ChooseAction(Tile, Input), EFarmAction::Harvest);
			FTileMutation().SetWater(0).ApplyTo(Tile);
			TestEq(*this, TEXT("Ripe crop on dry land"), ChooseAction(Tile, Input), EFarmAction::Harvest);
		});

		It("waters empty farmland when there is no seed", [this]()
		{
			using namespace TileFarming;
			auto Tile = MakeTile(ETileType::Farmland);
			TestEq(*this, TEXT("No seed"), ChooseAction(Tile, FFarmActionInput()), EFarmAction::Water);
			Tile.Water = 100;
			TestEq(*this, TEXT("No seed, full"), ChooseAction(Tile, FFarmActionInput()), EFarmAction::None);

			FFarmActionInput Seed;
			Seed.bHasSeed = true;
			TestEq(*this, TEXT("Seed on watered farmland"), ChooseAction(Tile, Seed), EFarmAction::Plant);
		});

		It("does nothing on sand, rock or water", [this]()
		{
			using namespace TileFarming;
			FFarmActionInput Input;
			Input.bHasSeed = true;
			for (const auto Type : { ETileType::Sand, ETileType::Rock, ETileType::Water })
			{
				TestEq(*this, *UEnum::GetValueAsString(Type), ChooseAction(MakeTile(Type), Input), EFarmAction::None);
			}
		});

		It("changes tiles only for tilling and watering", [this]()
		{
			using namespace TileFarming;
			FTileMutation Mutation;
			FName Step;
			auto Tile = MakeTile(ETileType::Grass);
			TestTrue(TEXT("Till"), MakeActionMutation(EFarmAction::Till, Tile, Mutation, Step));
			TestEq(*this, TEXT("Till step"), Step, TillStep);
			Mutation.ApplyTo(Tile);
			TestTrue(TEXT("Water"), MakeActionMutation(EFarmAction::Water, Tile, Mutation, Step));
			TestEq(*this, TEXT("Water step"), Step, WaterStep);
			TestFalse(TEXT("Plant"), MakeActionMutation(EFarmAction::Plant, Tile, Mutation, Step));
			TestFalse(TEXT("Harvest"), MakeActionMutation(EFarmAction::Harvest, Tile, Mutation, Step));
			TestFalse(TEXT("None"), MakeActionMutation(EFarmAction::None, Tile, Mutation, Step));
		});

		It("dries watered land and keeps other flags", [this]()
		{
			auto Tile = MakeTile(ETileType::Farmland, ETileFlags::Occupied);
			Tile.Water = 10;
			const int32 Level = SoilWater::Evaporate(Tile.Water, Tile.Type, Tile.Moisture);
			const auto Dry = FTileMutation().SetWater(static_cast<uint8>(Level));
			TestEq(*this, TEXT("Changed"), Dry.ApplyTo(Tile), ETileField::Water);
			TestFalse(TEXT("Dry"), Tile.IsWet());
			TestTrue(TEXT("Still occupied"), Tile.HasFlag(ETileFlags::Occupied));
		});

		It("reaches listeners as a gameplay change with its step", [this]()
		{
			auto* World = NewObject<UTileWorldSubsystem>();
			World->SetGrid(MakeGrid({ TEXT("GG"), TEXT("GW") }));

			TArray<FTileChange> Changes;
			TArray<FIntPoint> ChangedTiles;
			World->OnTileChanged.AddLambda([&Changes](const FTileChange& Change) { Changes.Add(Change); });
			World->OnTilesChanged.AddLambda([&ChangedTiles](TConstArrayView<FIntPoint> Tiles) { ChangedTiles.Append(Tiles.GetData(), Tiles.Num()); });

			const auto Target = FIntPoint(1, 0);
			FTileMutation Mutation;
			FTileChangeContext Context;
			Context.Source = ETileMutationSource::Gameplay;
			const auto& Tile = World->GetGrid().GetTile(Target);
			const auto Action = TileFarming::ChooseAction(Tile, TileFarming::FFarmActionInput());
			TestTrue(TEXT("Grass can be used"), TileFarming::MakeActionMutation(Action, Tile, Mutation, Context.Step));
			World->MutateTile(Target, Mutation, Context);

			if (!TestEq(*this, TEXT("Change events"), Changes.Num(), 1)) return;
			TestEq(*this, TEXT("Source"), Changes[0].Context.Source, ETileMutationSource::Gameplay);
			TestEq(*this, TEXT("Step"), Changes[0].Context.Step, TileFarming::TillStep);
			TestEq(*this, TEXT("After"), Changes[0].After.Type, ETileType::Farmland);
			if (TestEq(*this, TEXT("Changed tile count"), ChangedTiles.Num(), 1)) TestEq(*this, TEXT("Changed tile"), ChangedTiles[0], Target);
			TestEq(*this, TEXT("Map"), DescribeTypes(World->GetGrid()), FString(TEXT("GF/GW")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
