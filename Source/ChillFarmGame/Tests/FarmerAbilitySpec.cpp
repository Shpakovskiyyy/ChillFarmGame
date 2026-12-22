// Specs for the farmer's ability system: energy, effects, farm actions and what a save keeps of them. Each
// spec makes its own small game world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmSaveGame.h"
#include "FarmerEffects.h"
#include "FarmerTags.h"
#include "ShippingSubsystem.h"
#include "TileWorldSubsystem.h"

using TileFarming::EFarmAction;


BEGIN_DEFINE_SPEC(FFarmerAbilitySpec, "ChillFarmGame.Farming.FarmerAbility", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmerAbilitySpec)

void FFarmerAbilitySpec::Define()
{
	Describe("Energy", [this]()
	{
		It("starts full and stays between 0 and the maximum", [this]()
		{
			FFarmerTestWorld Test;
			TestEqual(TEXT("Maximum"), Test.Farmer->GetMaxEnergy(), 100.f);
			TestEqual(TEXT("Full"), Test.Farmer->GetEnergy(), 100.f);

			Test.Farmer->ChangeEnergy(-30.f);
			TestEqual(TEXT("Taken"), Test.Farmer->GetEnergy(), 70.f);
			Test.Farmer->ChangeEnergy(500.f);
			TestEqual(TEXT("Not above the maximum"), Test.Farmer->GetEnergy(), 100.f);
			// Nothing is owed or kept past the limits.
			Test.Farmer->ChangeEnergy(-30.f);
			TestEqual(TEXT("No hidden surplus"), Test.Farmer->GetEnergy(), 70.f);
			Test.Farmer->ChangeEnergy(-500.f);
			TestEqual(TEXT("Not below 0"), Test.Farmer->GetEnergy(), 0.f);
			Test.Farmer->ChangeEnergy(10.f);
			TestEqual(TEXT("No hidden debt"), Test.Farmer->GetEnergy(), 10.f);

			Test.Farmer->RefillEnergy();
			TestEqual(TEXT("Refilled"), Test.Farmer->GetEnergy(), 100.f);
		});

		It("comes down with the maximum", [this]()
		{
			FFarmerTestWorld Test;
			Test.AbilitySystem->SetNumericAttributeBase(UFarmerAttributeSet::GetMaxEnergyAttribute(), 60.f);
			TestEqual(TEXT("Energy"), Test.Farmer->GetEnergy(), 60.f);
		});
	});

	Describe("Effects", [this]()
	{
		It("tire the farmer for six hours", [this]()
		{
			FFarmerTestWorld Test;
			auto GetSpeed = [&Test]() { return Test.AbilitySystem->GetNumericAttribute(UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute()); };
			TestFalse(TEXT("Not tired at first"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));

			Test.Farmer->ApplyEffect(UFarmerEffect_Tired::StaticClass());
			TestTrue(TEXT("Tired"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			TestEqual(TEXT("Hours left"), Test.Farmer->GetEffectHoursLeft(UFarmerEffect_Tired::StaticClass()), 6.f, 0.01f);
			TestEqual(TEXT("Till"), Test.Farmer->GetEnergyCost(EFarmAction::Till), 5.f);
			TestEqual(TEXT("Water"), Test.Farmer->GetEnergyCost(EFarmAction::Water), 3.f);
			TestEqual(TEXT("Speed"), GetSpeed(), 0.9f, 0.001f);

			// An hour is 30 s of a 600 s day.
			Test.Advance(90.f);
			TestEqual(TEXT("Half way"), Test.Farmer->GetEffectHoursLeft(UFarmerEffect_Tired::StaticClass()), 3.f, 0.05f);
			TestTrue(TEXT("Still tired"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));

			Test.Advance(91.f);
			TestFalse(TEXT("Over"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			TestEqual(TEXT("No hours left"), Test.Farmer->GetEffectHoursLeft(UFarmerEffect_Tired::StaticClass()), 0.f);
			TestEqual(TEXT("Till costs the same again"), Test.Farmer->GetEnergyCost(EFarmAction::Till), 4.f);
			TestEqual(TEXT("Speed back"), GetSpeed(), 1.f, 0.001f);
		});

		It("start over instead of adding up", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->ApplyEffect(UFarmerEffect_Tired::StaticClass(), 1.f);
			Test.Farmer->ApplyEffect(UFarmerEffect_Tired::StaticClass(), 4.f);
			TestEqual(TEXT("Hours"), Test.Farmer->GetEffectHoursLeft(UFarmerEffect_Tired::StaticClass()), 4.f, 0.01f);
			TestEqual(TEXT("Till, tired once"), Test.Farmer->GetEnergyCost(EFarmAction::Till), 5.f);
		});
	});

	Describe("The night", [this]()
	{
		It("sells the bin and refills energy", [this]()
		{
			FFarmerTestWorld Test;
			auto* Crop = NewObject<UCropType>();
			Crop->SellPrice = 30;
			auto* Shipping = Test.World->GetSubsystem<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, Crop, 3);

			const int32 Before = Test.Farmer->GetMoney();
			Test.Farmer->ChangeEnergy(-40.f);
			Test.Farmer->RunNight(1, Shipping);
			TestEqual(TEXT("Paid"), Test.Farmer->GetMoney(), Before + 90);
			TestEqual(TEXT("Energy"), Test.Farmer->GetEnergy(), 100.f);
			TestFalse(TEXT("Went to bed: not tired"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
		});

		It("leaves the farmer tired when the clock ran out, for one morning", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->RunNight(1, nullptr, 26.f);
			TestTrue(TEXT("Tired"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			TestEqual(TEXT("Half the energy"), Test.Farmer->GetEnergy(), 50.f);

			Test.Farmer->RunNight(1, nullptr, 23.f);
			TestFalse(TEXT("Slept it off"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			TestEqual(TEXT("Energy is full"), Test.Farmer->GetEnergy(), 100.f);
		});

		It("gives less energy after midnight, whatever was left", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->RunNight(1, nullptr, 24.5f);
			TestEqual(TEXT("Full at bedtime"), Test.Farmer->GetEnergy(), 75.f);
			TestFalse(TEXT("Not tired"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			Test.Farmer->ChangeEnergy(-70.f);
			Test.Farmer->RunNight(1, nullptr, 24.5f);
			TestEqual(TEXT("Almost empty at bedtime"), Test.Farmer->GetEnergy(), 75.f);
		});
	});

	Describe("Walking speed", [this]()
	{
		It("goes up while sprinting, for energy", [this]()
		{
			FFarmerTestWorld Test;
			auto GetSpeed = [&Test]() { return Test.AbilitySystem->GetNumericAttribute(UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute()); };

			Test.Farmer->UpdateSprint(true, 2.f);
			Test.Farmer->UpdateSprint(true, 2.f);
			TestEqual(TEXT("Sprinting"), GetSpeed(), 1.6f, 0.001f);
			TestEqual(TEXT("Took 2"), Test.Farmer->GetEnergy(), 98.f, 0.001f);

			Test.Farmer->UpdateSprint(false, 2.f);
			TestEqual(TEXT("Walking"), GetSpeed(), 1.f, 0.001f);
			TestEqual(TEXT("Nothing comes back"), Test.Farmer->GetEnergy(), 98.f, 0.001f);

			Test.Farmer->ChangeEnergy(-90.f);
			Test.Farmer->UpdateSprint(true, 2.f);
			TestEqual(TEXT("Too little energy"), GetSpeed(), 1.f, 0.001f);
		});

		It("goes down with the load, also after the night and a load", [this]()
		{
			auto GetSpeed = [](const FFarmerTestWorld& InTest) { return InTest.AbilitySystem->GetNumericAttribute(UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute()); };
			const auto* Crop = GetDefault<UCropType>();
			FSavedFarmer Saved;
			{
				FFarmerTestWorld Test;
				const auto* Seed = Test.Farmer->GetStartingSeedCrop();
				Test.Farmer->RemoveItem(EItemKind::Seed, Seed, Test.Farmer->GetInventory().Count(EItemKind::Seed, Seed));

				Test.Farmer->AddItem(EItemKind::Produce, Crop, 50);
				TestEqual(TEXT("Half the capacity"), GetSpeed(Test), 1.f, 0.001f);
				Test.Farmer->AddItem(EItemKind::Produce, Crop, 50);
				TestEqual(TEXT("All of it"), GetSpeed(Test), 0.7f, 0.001f);
				Test.Farmer->RunNight(1, nullptr);
				TestEqual(TEXT("Still carried the next day"), GetSpeed(Test), 0.7f, 0.001f);
				Test.Farmer->CaptureTo(Saved);
			}
			TestEqual(TEXT("Not saved as an effect"), Saved.Effects.Num(), 0);
			FFarmerTestWorld Loaded;
			Loaded.Farmer->RestoreFrom(Saved);
			TestEqual(TEXT("Loaded"), GetSpeed(Loaded), 0.7f, 0.001f);

			Loaded.Farmer->RemoveItem(EItemKind::Produce, Crop, 100);
			TestEqual(TEXT("Put down"), GetSpeed(Loaded), 1.f, 0.001f);
		});
	});

	Describe("Tools", [this]()
	{
		It("work several tiles at once when upgraded, for one use", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("GGWG") }));
			Test.Farmer->AddMoney(1000);
			TestTrue(TEXT("Upgraded"), Test.Farmer->UpgradeTool(EFarmTool::Hoe));
			TestEqual(TEXT("Paid"), Test.Farmer->GetMoney(), 600);

			const auto Result = Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(0, 0), FFarmToolSlot::MakeTool(EFarmTool::Hoe), FIntPoint(1, 0));
			TestEqual(TEXT("Two of three: one is water"), Result.Tiles, 2);
			TestTrue(TEXT("The second tile"), Tiles->GetGrid().GetTile(FIntPoint(1, 0)).Type == ETileType::Farmland);
			TestTrue(TEXT("Not the fourth"), Tiles->GetGrid().GetTile(FIntPoint(3, 0)).Type == ETileType::Grass);
			TestEqual(TEXT("One use of energy"), Test.Farmer->GetEnergy(), 96.f);
			TestEqual(TEXT("One use of wear"), Test.Farmer->GetHoeWear().Durability, 99);
			TestEqual(TEXT("Experience per tile"), Test.Farmer->GetXp(), 2);
		});

		It("add one pour to each field's own water level in one batch", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("FFF") }));
			const auto Target = FIntPoint(0, 0);
			const auto Neighbour = FIntPoint(1, 0);
			Tiles->MutateTile(Target, FTileMutation().SetWater(40), FTileChangeContext());
			Tiles->MutateTile(Neighbour, FTileMutation().SetWater(80), FTileChangeContext());
			Test.Farmer->AddMoney(1000);
			TestTrue(TEXT("Upgraded"), Test.Farmer->UpgradeTool(EFarmTool::WateringCan));
			const auto Can = FFarmToolSlot::MakeTool(EFarmTool::WateringCan);
			const int32 Before = Test.Farmer->GetCanWater();

			int32 Batches = 0;
			const auto Handle = Tiles->OnTilesChanged.AddLambda([&Batches](TConstArrayView<FIntPoint>) { ++Batches; });
			const auto Result = Test.Farmer->DoFarmAction(EFarmAction::Water, Target, Can, FIntPoint(1, 0));
			Tiles->OnTilesChanged.Remove(Handle);

			TestTrue(TEXT("Poured"), Result.bDone);
			TestEqual(TEXT("One batch"), Batches, 1);
			TestEqual(TEXT("Worked all three"), Result.Tiles, 3);
			const auto& Grid = Tiles->GetGrid();
			TestEqual(TEXT("Second pour"), static_cast<int32>(Grid.GetTile(Target).Water), 80);
			TestEqual(TEXT("Topped up"), static_cast<int32>(Grid.GetTile(Neighbour).Water), 100);
			TestEqual(TEXT("First pour"), static_cast<int32>(Grid.GetTile(FIntPoint(2, 0)).Water), 40);
			TestEqual(TEXT("One unit per tile"), Test.Farmer->GetCanWater(), Before - 3);
		});

		It("spend the can's water to the last unit and fill it again", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("FFW") }));
			const auto Can = FFarmToolSlot::MakeTool(EFarmTool::WateringCan);
			Test.Farmer->UseTool(EFarmAction::Water, Test.Farmer->GetCanCapacity() - 1);
			TestEqual(TEXT("One left"), Test.Farmer->GetCanWater(), 1);

			TestTrue(TEXT("The last unit"), Test.Farmer->DoFarmAction(EFarmAction::Water, FIntPoint(0, 0), Can).bDone);
			TestEqual(TEXT("Empty"), Test.Farmer->GetCanWater(), 0);
			TestEqual(TEXT("It took energy"), Test.Farmer->GetEnergy(), 98.f);
			TestFalse(TEXT("Refused"), Test.Farmer->DoFarmAction(EFarmAction::Water, FIntPoint(1, 0), Can).bDone);
			TestFalse(TEXT("Still dry"), Tiles->GetGrid().GetTile(FIntPoint(1, 0)).IsWet());

			TestTrue(TEXT("Filled"), Test.Farmer->DoFarmAction(EFarmAction::Refill, FIntPoint(2, 0), Can).bDone);
			TestEqual(TEXT("Full"), Test.Farmer->GetCanWater(), 20);
			TestEqual(TEXT("For free"), Test.Farmer->GetEnergy(), 98.f);
			TestFalse(TEXT("Full already"), Test.Farmer->DoFarmAction(EFarmAction::Refill, FIntPoint(2, 0), Can).bDone);
		});

		It("break after their last use until repaired", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(TileTestUtils::MakeGrid({ TEXT("GG") }));
			const auto Hoe = FFarmToolSlot::MakeTool(EFarmTool::Hoe);
			for (int32 Use = 1; Use < 100; ++Use) Test.Farmer->UseTool(EFarmAction::Till, 1);
			TestTrue(TEXT("The last use"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(0, 0), Hoe).bDone);
			TestEqual(TEXT("It took energy"), Test.Farmer->GetEnergy(), 96.f);
			TestTrue(TEXT("Broken"), Test.Farmer->GetActionBlock(EFarmAction::Till) == EFarmActionBlock::ToolBroken);
			TestFalse(TEXT("Refused"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(1, 0), Hoe).bDone);

			TestFalse(TEXT("No money"), Test.Farmer->RepairHoe());
			Test.Farmer->AddMoney(1000);
			TestTrue(TEXT("Repaired"), Test.Farmer->RepairHoe());
			TestEqual(TEXT("10g a point"), Test.Farmer->GetMoney(), 100);
			TestTrue(TEXT("Works again"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(1, 0), Hoe).bDone);
		});

		It("hold water at every level", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->AddMoney(10000);
			for (const int32 Expected : { 20, 40, 70, 70 })
			{
				TestEqual(TEXT("Capacity"), Test.Farmer->GetCanCapacity(), Expected);
				Test.Farmer->UpgradeTool(EFarmTool::WateringCan);
			}
			TestFalse(TEXT("No better one"), Test.Farmer->UpgradeTool(EFarmTool::WateringCan));
		});
	});

	Describe("Farm actions", [this]()
	{
		It("till, plant and water, and take their energy", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("GW") }));
			const FIntPoint Tile(0, 0);
			const auto* Seed = Test.Farmer->GetStartingSeedCrop();
			const int32 Seeds = Test.Farmer->GetInventory().Count(EItemKind::Seed, Seed);

			TestTrue(TEXT("Till"), Test.Farmer->DoFarmAction(EFarmAction::Till, Tile, FFarmToolSlot::MakeTool(EFarmTool::Hoe)).bDone);
			TestTrue(TEXT("Farmland"), Tiles->GetGrid().GetTile(Tile).Type == ETileType::Farmland);
			TestEqual(TEXT("Till took 4"), Test.Farmer->GetEnergy(), 96.f);

			TestTrue(TEXT("Plant"), Test.Farmer->DoFarmAction(EFarmAction::Plant, Tile, FFarmToolSlot::MakeSeeds(Seed)).bDone);
			TestTrue(TEXT("A crop"), Test.World->GetSubsystem<UCropSubsystem>()->HasCrop(Tile));
			TestEqual(TEXT("One seed less"), Test.Farmer->GetInventory().Count(EItemKind::Seed, Seed), Seeds - 1);
			TestEqual(TEXT("Plant took 1"), Test.Farmer->GetEnergy(), 95.f);

			TestTrue(TEXT("Water"), Test.Farmer->DoFarmAction(EFarmAction::Water, Tile, FFarmToolSlot::MakeTool(EFarmTool::WateringCan)).bDone);
			TestEqual(TEXT("Watered"), static_cast<int32>(Tiles->GetGrid().GetTile(Tile).Water), 40);
			TestEqual(TEXT("Water took 2"), Test.Farmer->GetEnergy(), 93.f);
		});

		It("harvest into the inventory", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("F") }));
			const FIntPoint Tile(0, 0);

			// One day, then ripe.
			auto* Type = NewObject<UCropType>();
			Type->Stages.SetNum(2);
			Type->Stages[0].Days = 1;
			Type->HarvestYield = 3;
			Crops->Plant(Tile, *Type);
			const auto Water = TileFarming::MakeWater(Tiles->GetGrid().GetTile(Tile), 40);
			Tiles->MutateTile(Tile, Water, FTileChangeContext());
			Crops->GrowOvernight(1);

			const auto Result = Test.Farmer->DoFarmAction(EFarmAction::Harvest, Tile, FFarmToolSlot::MakeTool(EFarmTool::Hand));
			TestTrue(TEXT("Done"), Result.bDone);
			TestTrue(TEXT("What was picked"), Result.Crop == Type);
			TestEqual(TEXT("How much"), Result.Yield, 3);
			TestEqual(TEXT("Carried"), Test.Farmer->GetInventory().Count(EItemKind::Produce, Type), 3);
			TestEqual(TEXT("Harvest took 1"), Test.Farmer->GetEnergy(), 99.f);
		});

		It("take nothing when the tile does not allow them", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(TileTestUtils::MakeGrid({ TEXT("GW") }));

			const auto Hoe = FFarmToolSlot::MakeTool(EFarmTool::Hoe);
			TestTrue(TEXT("Grass"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(0, 0), Hoe).bDone);
			const auto Left = Test.Farmer->GetEnergy();
			// Right after one that worked: its result must not be reported again.
			TestFalse(TEXT("Water"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(1, 0), Hoe).bDone);
			TestFalse(TEXT("Off the map"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(9, 9), Hoe).bDone);
			TestFalse(TEXT("Nothing"), Test.Farmer->DoFarmAction(EFarmAction::None, FIntPoint(0, 0), Hoe).bDone);
			TestEqual(TEXT("Energy"), Test.Farmer->GetEnergy(), Left);
		});

		It("are refused when the farmer is too tired", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			Tiles->SetGrid(TileTestUtils::MakeGrid({ TEXT("GG") }));
			const auto Hoe = FFarmToolSlot::MakeTool(EFarmTool::Hoe);

			Test.Farmer->ChangeEnergy(-96.f);
			TestTrue(TEXT("4 left is enough"), Test.Farmer->CanAfford(EFarmAction::Till));
			Test.Farmer->ApplyEffect(UFarmerEffect_Tired::StaticClass());
			TestFalse(TEXT("Not when it costs 5"), Test.Farmer->CanAfford(EFarmAction::Till));
			TestFalse(TEXT("Refused"), Test.Farmer->DoFarmAction(EFarmAction::Till, FIntPoint(0, 0), Hoe).bDone);
			TestTrue(TEXT("Still grass"), Tiles->GetGrid().GetTile(FIntPoint(0, 0)).Type == ETileType::Grass);
			TestEqual(TEXT("Nothing taken"), Test.Farmer->GetEnergy(), 4.f);
		});
	});

	Describe("Saving", [this]()
	{
		It("keeps energy and effects with their time left", [this]()
		{
			FSavedFarmer Saved;
			{
				FFarmerTestWorld Test;
				Test.Farmer->ApplyEffect(UFarmerEffect_Tired::StaticClass());
				Test.Farmer->ChangeEnergy(-35.f);
				Test.Advance(60.f);
				Test.Farmer->CaptureTo(Saved);
			}
			TestEqual(TEXT("One effect"), Saved.Effects.Num(), 1);

			FFarmerTestWorld Loaded;
			Loaded.Farmer->RestoreFrom(Saved);
			TestEqual(TEXT("Energy"), Loaded.Farmer->GetEnergy(), 65.f);
			TestTrue(TEXT("Tired"), Loaded.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			TestEqual(TEXT("Hours left"), Loaded.Farmer->GetEffectHoursLeft(UFarmerEffect_Tired::StaticClass()), 4.f, 0.05f);
		});

		It("replaces the effects of the moment, and older saves have none", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->ApplyEffect(UFarmerEffect_Tired::StaticClass());
			FSavedFarmer Old;
			Old.Energy = 50.f;
			Test.Farmer->RestoreFrom(Old);
			TestFalse(TEXT("Not tired"), Test.AbilitySystem->HasMatchingGameplayTag(FarmerTags::State_Tired));
			TestEqual(TEXT("Energy"), Test.Farmer->GetEnergy(), 50.f);
		});

		It("drops an effect that no longer exists", [this]()
		{
			AddExpectedMessage(TEXT("NoSuchEffect"), EAutomationExpectedMessageFlags::Contains, 0);
			FFarmerTestWorld Test;
			FSavedFarmer Saved;
			Saved.Energy = 80.f;
			Saved.Effects.AddDefaulted_GetRef().Effect = FSoftClassPath(TEXT("/Script/ChillFarmGame.NoSuchEffect"));
			Test.Farmer->RestoreFrom(Saved);
			TestEqual(TEXT("The rest is loaded"), Test.Farmer->GetEnergy(), 80.f);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
