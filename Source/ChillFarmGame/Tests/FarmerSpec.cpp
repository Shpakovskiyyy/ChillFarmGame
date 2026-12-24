// Specs for the farmer: the inventory, what each tool does, the save of that, money, and the geometry of the
// radial menu. No world needed; energy, effects and farm actions are in FarmerAbilitySpec.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropGrowth.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmInventory.h"
#include "FarmSaveGame.h"
#include "FarmTool.h"
#include "FarmerComponent.h"
#include "FarmStation.h"
#include "ShippingSubsystem.h"
#include "RadialMenuWidget.h"
#include "TileFarming.h"
#include "TileInfo.h"

using namespace TileTestUtils;

namespace FarmerSpecPrivate
{
	FTileData MakeFarmTile(ETileType InType)
	{
		FTileData Tile;
		Tile.Type = InType;
		Tile.Biome = EBiomeType::Plains;
		Tile.Height = 1;
		return Tile;
	}
}

using namespace FarmerSpecPrivate;


BEGIN_DEFINE_SPEC(FFarmerSpec, "ChillFarmGame.Farming.Farmer", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmerSpec)

void FFarmerSpec::Define()
{
	Describe("Inventory", [this]()
	{
		It("counts each item per crop and kind", [this]()
		{
			const auto* Carrot = NewObject<UCropType>();
			const auto* Bean = NewObject<UCropType>();
			FFarmInventory Inventory;
			Inventory.Add(EItemKind::Seed, Carrot, 5);
			Inventory.Add(EItemKind::Produce, Carrot, 2);
			Inventory.Add(EItemKind::Seed, Bean, 1);
			Inventory.Add(EItemKind::Seed, Carrot, 3);

			TestEqual(TEXT("Carrot seeds"), Inventory.Count(EItemKind::Seed, Carrot), 8);
			TestEqual(TEXT("Carrots"), Inventory.Count(EItemKind::Produce, Carrot), 2);
			TestEqual(TEXT("Bean seeds"), Inventory.Count(EItemKind::Seed, Bean), 1);
			TestEqual(TEXT("Beans"), Inventory.Count(EItemKind::Produce, Bean), 0);
			TestEqual(TEXT("Stacks"), Inventory.GetStacks().Num(), 3);
		});

		It("ignores a missing crop and counts below one", [this]()
		{
			FFarmInventory Inventory;
			Inventory.Add(EItemKind::Seed, nullptr, 5);
			Inventory.Add(EItemKind::Seed, NewObject<UCropType>(), 0);
			TestTrue(TEXT("Empty"), Inventory.IsEmpty());
		});

		It("removes only when there are enough, and drops an emptied stack", [this]()
		{
			const auto* Carrot = NewObject<UCropType>();
			FFarmInventory Inventory;
			Inventory.Add(EItemKind::Seed, Carrot, 2);

			TestFalse(TEXT("Three of two"), Inventory.Remove(EItemKind::Seed, Carrot, 3));
			TestEqual(TEXT("Untouched"), Inventory.Count(EItemKind::Seed, Carrot), 2);
			TestTrue(TEXT("Two of two"), Inventory.Remove(EItemKind::Seed, Carrot, 2));
			TestTrue(TEXT("Stack gone"), Inventory.IsEmpty());
			TestFalse(TEXT("From nothing"), Inventory.Remove(EItemKind::Seed, Carrot, 1));
		});

		It("splits an item into stacks of 99 and counts over them", [this]()
		{
			const auto* Carrot = NewObject<UCropType>();
			FFarmInventory Inventory;
			Inventory.Add(EItemKind::Seed, Carrot, 90);
			TestEqual(TEXT("New count"), Inventory.Add(EItemKind::Seed, Carrot, 120), 210);
			TestEqual(TEXT("99, 99 and 12"), Inventory.GetStacks().Num(), 3);
			TestEqual(TEXT("One kind of seed"), Inventory.GetSeedCrops().Num(), 1);

			TestFalse(TEXT("More than there are"), Inventory.Remove(EItemKind::Seed, Carrot, 211));
			TestTrue(TEXT("Over two stacks"), Inventory.Remove(EItemKind::Seed, Carrot, 100));
			TestEqual(TEXT("Left"), Inventory.Count(EItemKind::Seed, Carrot), 110);
			TestEqual(TEXT("99 and 11"), Inventory.GetStacks().Num(), 2);
		});

		It("keeps seed crops in the order they were picked up", [this]()
		{
			const auto* A = NewObject<UCropType>();
			const auto* B = NewObject<UCropType>();
			const auto* C = NewObject<UCropType>();
			FFarmInventory Inventory;
			Inventory.Add(EItemKind::Seed, B, 1);
			Inventory.Add(EItemKind::Produce, C, 1);
			Inventory.Add(EItemKind::Seed, A, 1);
			Inventory.Add(EItemKind::Seed, B, 4);

			const auto Seeds = Inventory.GetSeedCrops();
			TestEqual(TEXT("Seed crops"), Seeds.Num(), 2);
			TestTrue(TEXT("B first, A second"), Seeds.Num() == 2 && Seeds[0] == B && Seeds[1] == A);
		});
	});

	Describe("Tools", [this]()
	{
		using TileFarming::EFarmAction;

		It("do only their own action", [this]()
		{
			TileFarming::FFarmActionInput Seed;
			Seed.bHasSeed = true;
			TileFarming::FFarmActionInput Ripe;
			Ripe.bHasCrop = true;
			Ripe.bCropRipe = true;

			const auto Grass = MakeFarmTile(ETileType::Grass);
			const auto Farmland = MakeFarmTile(ETileType::Farmland);

			auto Check = [this](const TCHAR* InWhat, EFarmAction InGot, EFarmAction InExpected)
			{
				TestEq(*this, InWhat, InGot, InExpected);
			};
			Check(TEXT("Hoe on grass"), FarmTools::ActionFor(EFarmTool::Hoe, Grass, Seed), EFarmAction::Till);
			Check(TEXT("Hoe on farmland"), FarmTools::ActionFor(EFarmTool::Hoe, Farmland, Seed), EFarmAction::None);
			Check(TEXT("Can on dry farmland"), FarmTools::ActionFor(EFarmTool::WateringCan, Farmland, Seed), EFarmAction::Water);
			Check(TEXT("Can on grass"), FarmTools::ActionFor(EFarmTool::WateringCan, Grass, Seed), EFarmAction::None);
			Check(TEXT("Seeds on empty farmland"), FarmTools::ActionFor(EFarmTool::Seeds, Farmland, Seed), EFarmAction::Plant);
			Check(TEXT("Seeds on grass"), FarmTools::ActionFor(EFarmTool::Seeds, Grass, Seed), EFarmAction::None);
			Check(TEXT("Seeds without seeds"), FarmTools::ActionFor(EFarmTool::Seeds, Farmland, TileFarming::FFarmActionInput()), EFarmAction::None);
			Check(TEXT("Seeds on a crop"), FarmTools::ActionFor(EFarmTool::Seeds, Farmland, Ripe), EFarmAction::None);
			Check(TEXT("Hand on a ripe crop"), FarmTools::ActionFor(EFarmTool::Hand, Farmland, Ripe), EFarmAction::Harvest);
			Check(TEXT("Hand on empty farmland"), FarmTools::ActionFor(EFarmTool::Hand, Farmland, Seed), EFarmAction::None);
		});
	});

	Describe("Farmer", [this]()
	{
		It("lists the tools first, then one slot per carried seed", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			const auto* Carrot = NewObject<UCropType>();
			Farmer->AddItem(EItemKind::Produce, Carrot, 3);
			Farmer->AddItem(EItemKind::Seed, Carrot, 2);

			const auto Slots = Farmer->GetToolSlots();
			TestEqual(TEXT("Slots"), Slots.Num(), 7);
			TestTrue(TEXT("Hand, hoe, can"), Slots.Num() == 7 && Slots[0].Tool == EFarmTool::Hand && Slots[1].Tool == EFarmTool::Hoe && Slots[2].Tool == EFarmTool::WateringCan);
			TestTrue(TEXT("Axe, pickaxe, rod"), Slots.Num() == 7 && Slots[3].Tool == EFarmTool::Axe && Slots[4].Tool == EFarmTool::Pickaxe && Slots[5].Tool == EFarmTool::Rod);
			TestTrue(TEXT("Carrot seeds last"), Slots.Num() == 7 && Slots[6] == FFarmToolSlot::MakeSeeds(Carrot));
		});

		It("goes back to the hand when the selected seeds run out", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			const auto* Carrot = NewObject<UCropType>();
			Farmer->AddItem(EItemKind::Seed, Carrot, 1);
			Farmer->SelectSlot(FFarmToolSlot::MakeSeeds(Carrot));
			TestTrue(TEXT("Seeds in hand"), Farmer->GetSelectedSlot().Tool == EFarmTool::Seeds);

			Farmer->RemoveItem(EItemKind::Seed, Carrot, 1);
			TestTrue(TEXT("Hand"), Farmer->GetSelectedSlot().Tool == EFarmTool::Hand);

			Farmer->SelectSlot(FFarmToolSlot::MakeSeeds(Carrot));
			TestTrue(TEXT("Cannot pick seeds it does not carry"), Farmer->GetSelectedSlot().Tool == EFarmTool::Hand);
		});

		It("saves and restores the inventory and tool", [this]()
		{
			// The class default object resolves from its path, like a crop asset would.
			const auto* Placeholder = GetDefault<UCropType>();
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(EItemKind::Seed, Placeholder, 7);
			Farmer->AddItem(EItemKind::Produce, Placeholder, 3);
			Farmer->SelectSlot(FFarmToolSlot::MakeSeeds(Placeholder));

			FSavedFarmer Saved;
			Farmer->CaptureTo(Saved);

			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->AddItem(EItemKind::Seed, NewObject<UCropType>(), 99);
			TestEqual(TEXT("Dropped"), Loaded->RestoreFrom(Saved), 0);
			TestEqual(TEXT("Seeds"), Loaded->GetInventory().Count(EItemKind::Seed, Placeholder), 7);
			TestEqual(TEXT("Produce"), Loaded->GetInventory().Count(EItemKind::Produce, Placeholder), 3);
			TestEqual(TEXT("Only the saved stacks"), Loaded->GetInventory().GetStacks().Num(), 2);
			TestTrue(TEXT("Tool"), Loaded->GetSelectedSlot() == FFarmToolSlot::MakeSeeds(Placeholder));
		});

		It("saves tools and experience, and older saves get whole tools", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(10000);
			Farmer->UpgradeTool(EFarmTool::Hoe);
			Farmer->UpgradeTool(EFarmTool::WateringCan);
			Farmer->UseTool(TileFarming::EFarmAction::Till, 3);
			Farmer->UseTool(TileFarming::EFarmAction::Water, 5);
			TestFalse(TEXT("Not yet level 2"), Farmer->AddXp(99));
			TestTrue(TEXT("Level 2"), Farmer->AddXp(1));

			FSavedFarmer Saved;
			Farmer->CaptureTo(Saved);
			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(Saved);
			TestEqual(TEXT("Hoe level"), Loaded->GetToolLevel(EFarmTool::Hoe), 1);
			TestEqual(TEXT("Can level"), Loaded->GetToolLevel(EFarmTool::WateringCan), 1);
			TestEqual(TEXT("Hoe wear"), Loaded->GetHoeWear().Durability, 99);
			// Upgrading does not fill it: 20 less 5.
			TestEqual(TEXT("Water"), Loaded->GetCanWater(), 15);
			TestEqual(TEXT("Level"), Loaded->GetLevel(), 2);

			Loaded->RestoreFrom(FSavedFarmer());
			TestEqual(TEXT("Old save: hoe level"), Loaded->GetToolLevel(EFarmTool::Hoe), 0);
			TestEqual(TEXT("Old save: whole hoe"), Loaded->GetHoeWear().Durability, 100);
			TestEqual(TEXT("Old save: full can"), Loaded->GetCanWater(), 20);
			TestEqual(TEXT("Old save: level"), Loaded->GetLevel(), 1);
		});

		It("works an upgraded tool away from the farmer", [this]()
		{
			const FIntPoint At(5, 5);
			TestTrue(TEXT("Right"), FarmActions::GetFacing(At, FIntPoint(7, 4), FVector::ZeroVector) == FIntPoint(1, 0));
			TestTrue(TEXT("Up"), FarmActions::GetFacing(At, FIntPoint(5, 4), FVector::ZeroVector) == FIntPoint(0, -1));
			TestTrue(TEXT("Own tile: where they look"), FarmActions::GetFacing(At, At, FVector(0.2, 0.9, 0.0)) == FIntPoint(0, 1));
		});

		It("drops saved items whose crop is gone", [this]()
		{
			FSavedFarmer Saved;
			auto& Stack = Saved.Items.AddDefaulted_GetRef();
			Stack.Crop = FSoftObjectPath(TEXT("/Game/Does/Not/Exist.Exist"));
			Stack.Count = 4;

			auto* Farmer = NewObject<UFarmerComponent>();
			TestEqual(TEXT("Dropped"), Farmer->RestoreFrom(Saved), 1);
			TestTrue(TEXT("Empty"), Farmer->GetInventory().IsEmpty());
		});
	});

	Describe("Tile wheel", [this]()
	{
		using TileFarming::EFarmAction;

		It("lists every allowed action in loop order", [this]()
		{
			TileFarming::FFarmActionInput Seed;
			Seed.bHasSeed = true;
			TileFarming::FFarmActionInput Ripe;
			Ripe.bHasCrop = true;
			Ripe.bCropRipe = true;

			const auto Fresh = TileFarming::GetAllowedActions(MakeFarmTile(ETileType::Farmland), Seed);
			TestEqual(TEXT("Empty dry farmland: plant and water"), Fresh.Num(), 2);
			TestTrue(TEXT("Plant before water"), Fresh.Num() == 2 && Fresh[0] == EFarmAction::Plant && Fresh[1] == EFarmAction::Water);

			const auto Harvest = TileFarming::GetAllowedActions(MakeFarmTile(ETileType::Farmland), Ripe);
			TestTrue(TEXT("Ripe crop on dry farmland: harvest, then water"), Harvest.Num() == 2 && Harvest[0] == EFarmAction::Harvest && Harvest[1] == EFarmAction::Water);

			TestTrue(TEXT("Grass: till"), TileFarming::GetAllowedActions(MakeFarmTile(ETileType::Grass), Seed) == TArray<EFarmAction>{ EFarmAction::Till });
			TestTrue(TEXT("Water: nothing"), TileFarming::GetAllowedActions(MakeFarmTile(ETileType::Water), Seed).IsEmpty());
		});

		It("counts the watered days left until ripe", [this]()
		{
			// Stages of 2, 3 and 1 days, then the ripe stage.
			auto* Type = NewObject<UCropType>();
			Type->Stages.SetNum(4);
			Type->Stages[0].Days = 2;
			Type->Stages[1].Days = 3;
			Type->Stages[2].Days = 1;

			FCropState State;
			TestEqual(TEXT("Just planted"), CropGrowth::DaysUntilRipe(State, *Type), 6);
			State.DaysInStage = 1;
			TestEqual(TEXT("One day in"), CropGrowth::DaysUntilRipe(State, *Type), 5);
			State.Stage = 2;
			State.DaysInStage = 0;
			TestEqual(TEXT("Last growing stage"), CropGrowth::DaysUntilRipe(State, *Type), 1);
			State.Stage = 3;
			TestEqual(TEXT("Ripe"), CropGrowth::DaysUntilRipe(State, *Type), 0);
		});

		It("describes the surface, the crop, water and soil", [this]()
		{
			auto Tile = MakeFarmTile(ETileType::Farmland);
			Tile.Fertility = 42;
			Tile.Moisture = 37;

			const auto Bare = TileInfo::Describe(Tile, nullptr);
			TestEqual(TEXT("Title"), Bare.Title.ToString(), FString(TEXT("Farmland")));
			TestEqual(TEXT("Lines: water and soil"), Bare.Lines.Num(), 2);
			TestTrue(TEXT("Dry"), Bare.Lines.Num() == 2 && Bare.Lines[0].ToString().Contains(TEXT("needs water")));
			TestTrue(TEXT("Soil"), Bare.Lines.Num() == 2 && Bare.Lines[1].ToString().Contains(TEXT("42%")) && Bare.Lines[1].ToString().Contains(TEXT("37%")));

			const auto* Placeholder = GetDefault<UCropType>();
			FPlantedCrop Crop;
			Crop.Type = Placeholder;
			Tile.Water = 80;
			const auto Growing = TileInfo::Describe(Tile, &Crop);
			TestEqual(TEXT("Lines: crop, water and soil"), Growing.Lines.Num(), 3);
			const auto Expected = FString::Printf(TEXT("ripe in %d watered days"), CropGrowth::DaysUntilRipe(Crop.State, *Placeholder));
			TestTrue(TEXT("Crop and days left"), Growing.Lines.Num() == 3 && Growing.Lines[0].ToString().Contains(Expected));
			TestTrue(TEXT("Watered"), Growing.Lines.Num() == 3 && Growing.Lines[1].ToString() == TEXT("Watered today"));

			Tile.Water = 81;
			const auto Soaked = TileInfo::Describe(Tile, &Crop);
			TestTrue(TEXT("Waterlogged"), Soaked.Lines.Num() == 3 && Soaked.Lines[1].ToString() == TEXT("Waterlogged"));

			Crop.State.Stage = static_cast<uint8>(Placeholder->GetLastStage());
			const auto Ripe = TileInfo::Describe(Tile, &Crop);
			TestTrue(TEXT("Ripe"), Ripe.Lines.Num() == 3 && Ripe.Lines[0].ToString().Contains(TEXT("ready to harvest")));
		});

		It("names slopes and leaves soil off where nothing grows", [this]()
		{
			auto Slope = MakeFarmTile(ETileType::Grass);
			Slope.Slope = 1;
			TestEqual(TEXT("Slope title"), TileInfo::Describe(Slope, nullptr).Title.ToString(), FString(TEXT("Grass slope")));

			const auto Rock = TileInfo::Describe(MakeFarmTile(ETileType::Rock), nullptr);
			TestEqual(TEXT("Rock title"), Rock.Title.ToString(), FString(TEXT("Rock")));
			TestTrue(TEXT("No lines for rock"), Rock.Lines.IsEmpty());
		});
	});

	Describe("Money and stations", [this]()
	{
		It("ships only produce and sells the bin overnight", [this]()
		{
			auto* Crop = NewObject<UCropType>();
			Crop->SellPrice = 30;
			auto* Shipping = NewObject<UShippingSubsystem>();

			TestFalse(TEXT("Seeds are not shipped"), Shipping->Ship(EItemKind::Seed, Crop, 2));
			TestTrue(TEXT("Produce"), Shipping->Ship(EItemKind::Produce, Crop, 3));
			TestEqual(TEXT("Bin value"), Shipping->GetBinValue(), 90);

			auto* Farmer = NewObject<UFarmerComponent>();
			const int32 Before = Farmer->GetMoney();
			Farmer->RunNight(1, Shipping);
			TestEqual(TEXT("Paid"), Farmer->GetMoney(), Before + 90);
			TestEqual(TEXT("Payout total"), Farmer->GetLastNightPayout().Total, 90);
			TestEqual(TEXT("Sold stacks"), Farmer->GetLastNightPayout().Sold.Num(), 1);
			TestTrue(TEXT("Bin empty"), Shipping->GetBin().IsEmpty());

			Farmer->RunNight(1, Shipping);
			TestEqual(TEXT("Nothing the next night"), Farmer->GetLastNightPayout().Total, 0);
		});

		It("spends money only when there is enough", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			const int32 Money = Farmer->GetMoney();
			TestFalse(TEXT("Too much"), Farmer->TrySpend(Money + 1));
			TestEqual(TEXT("Untouched"), Farmer->GetMoney(), Money);
			TestTrue(TEXT("All of it"), Farmer->TrySpend(Money));
			TestEqual(TEXT("Broke"), Farmer->GetMoney(), 0);
			TestTrue(TEXT("Something free"), Farmer->TrySpend(0));
			TestFalse(TEXT("Less than nothing"), Farmer->TrySpend(-5));
			TestEqual(TEXT("Still broke"), Farmer->GetMoney(), 0);
		});

		It("puts every produce stack in the bin from the shipping bin", [this]()
		{
			auto* Carrot = NewObject<UCropType>();
			auto* Bean = NewObject<UCropType>();
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			FStationContext Context;
			Context.Farmer = Farmer;
			Context.Shipping = Shipping;

			const auto Empty = FarmStations::GetOptions(EFarmStationKind::ShippingBin, {}, Context);
			TestTrue(TEXT("Ship all is there but disabled"), Empty.Num() == 1 && Empty[0].Verb == EStationVerb::ShipAll && !Empty[0].bEnabled);

			Farmer->AddItem(EItemKind::Produce, Carrot, 2);
			Farmer->AddItem(EItemKind::Seed, Carrot, 4);
			Farmer->AddItem(EItemKind::Produce, Bean, 1);
			const auto Options = FarmStations::GetOptions(EFarmStationKind::ShippingBin, {}, Context);
			TestEqual(TEXT("Ship all, then one per produce"), Options.Num(), 3);
			TestTrue(TEXT("Ship all first, worth all produce"), Options.Num() == 3 && Options[0].bEnabled && Options[0].Money == 3 * Carrot->SellPrice);

			TestTrue(TEXT("Ship all"), FarmStations::Do(Options[0], Context));
			TestEqual(TEXT("No produce left"), Farmer->GetInventory().Count(EItemKind::Produce, Carrot) + Farmer->GetInventory().Count(EItemKind::Produce, Bean), 0);
			TestEqual(TEXT("Seeds stay"), Farmer->GetInventory().Count(EItemKind::Seed, Carrot), 4);
			TestEqual(TEXT("Bin"), Shipping->GetBinValue(), 3 * Carrot->SellPrice);
			TestFalse(TEXT("A second time there is nothing"), FarmStations::Do(Options[1], Context));
		});

		It("ships a crop of several stacks as one", [this]()
		{
			auto* Carrot = NewObject<UCropType>();
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			FStationContext Context;
			Context.Farmer = Farmer;
			Context.Shipping = Shipping;

			Farmer->AddItem(EItemKind::Produce, Carrot, 120);
			const auto Options = FarmStations::GetOptions(EFarmStationKind::ShippingBin, {}, Context);
			TestTrue(TEXT("Ship all and one crop"), Options.Num() == 2 && Options[0].Count == 120 && Options[1].Count == 120);
			TestTrue(TEXT("Ship it"), FarmStations::Do(Options[1], Context));
			const auto Payout = Shipping->SellAll();
			TestTrue(TEXT("One line"), Payout.Sold.Num() == 1 && Payout.Sold[0].Count == 120);
			// 195 for the first unit of each ten up to 100, then half price (13): 2,210, not 25 for each.
			TestEqual(TEXT("Paid for all, the market paying less and less"), Payout.Total, 2210);
			TestEqual(TEXT("As the wheel said"), Options[1].Money, Payout.Total);
		});

		It("sells seeds at the stall while the money lasts", [this]()
		{
			auto* Crop = NewObject<UCropType>();
			Crop->SeedPrice = 40;
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->TrySpend(Farmer->GetMoney() - 100);
			FStationContext Context;
			Context.Farmer = Farmer;

			const TArray<const UCropType*> Seeds = { Crop };
			const auto Options = FarmStations::GetOptions(EFarmStationKind::SeedStall, Seeds, Context);
			TestEqual(TEXT("One and five"), Options.Num(), 2);
			TestTrue(TEXT("One affordable, five not"), Options.Num() == 2 && Options[0].bEnabled && !Options[1].bEnabled && Options[1].Money == 200);

			TestTrue(TEXT("Buy one"), FarmStations::Do(Options[0], Context));
			TestEqual(TEXT("Paid"), Farmer->GetMoney(), 60);
			TestEqual(TEXT("Seed"), Farmer->GetInventory().Count(EItemKind::Seed, Crop), 1);
			TestFalse(TEXT("Disabled choice does nothing"), FarmStations::Do(Options[1], Context));
		});

		It("repairs and upgrades at the workbench", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(500);
			FStationContext Context;
			Context.Farmer = Farmer;

			auto Options = FarmStations::GetOptions(EFarmStationKind::Workbench, {}, Context);
			TestTrue(TEXT("Repair, the tools, the backpack, then the recipes"), Options.Num() > 6 && Options[2].Tool == EFarmTool::WateringCan && Options[5].Verb == EStationVerb::UpgradeBackpack && Options[6].Verb == EStationVerb::Craft);
			TestTrue(TEXT("Nothing to repair"), Options[0].Verb == EStationVerb::Repair && !Options[0].bEnabled);
			TestTrue(TEXT("Upgrade the hoe"), Options[1].bEnabled && FarmStations::Do(Options[1], Context));
			TestEqual(TEXT("Hoe level"), Farmer->GetToolLevel(EFarmTool::Hoe), 1);

			Farmer->UseTool(TileFarming::EFarmAction::Till, 1);
			Options = FarmStations::GetOptions(EFarmStationKind::Workbench, {}, Context);
			TestTrue(TEXT("Repair"), Options[0].bEnabled && Options[0].Money == 10 && FarmStations::Do(Options[0], Context));
			TestFalse(TEXT("Too little for the can"), Options[2].bEnabled);
			TestEqual(TEXT("Paid"), Farmer->GetMoney(), 90);
		});

		It("ends the day in bed", [this]()
		{
			auto* Days = NewObject<UDayCycleSubsystem>();
			FStationContext Context;
			Context.Farmer = NewObject<UFarmerComponent>();
			Context.DayCycle = Days;

			const auto Options = FarmStations::GetOptions(EFarmStationKind::Bed, {}, Context);
			TestTrue(TEXT("Sleep"), Options.Num() == 2 && Options[0].Verb == EStationVerb::Sleep && Options[0].bEnabled);
			const int32 Day = Days->GetDay();
			TestTrue(TEXT("Slept"), FarmStations::Do(Options[0], Context));
			TestEqual(TEXT("Next day"), Days->GetDay(), Day + 1);
		});

		It("saves money and keeps the starting money for older saves", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->TrySpend(30);
			FSavedFarmer Saved;
			Farmer->CaptureTo(Saved);

			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(Saved);
			TestEqual(TEXT("Money"), Loaded->GetMoney(), Farmer->GetMoney());

			FSavedFarmer Old;
			auto* FromOld = NewObject<UFarmerComponent>();
			const int32 Starting = FromOld->GetMoney();
			FromOld->RestoreFrom(Old);
			TestEqual(TEXT("Older save keeps the starting money"), FromOld->GetMoney(), Starting);
		});
	});

	Describe("Radial menu", [this]()
	{
		It("puts slice 0 straight up and goes clockwise", [this]()
		{
			TestEqual(TEXT("Up"), RadialMenu::IndexFromDirection(FVector2D(0, -100), 4, 10.f), 0);
			TestEqual(TEXT("Right"), RadialMenu::IndexFromDirection(FVector2D(100, 0), 4, 10.f), 1);
			TestEqual(TEXT("Down"), RadialMenu::IndexFromDirection(FVector2D(0, 100), 4, 10.f), 2);
			TestEqual(TEXT("Left"), RadialMenu::IndexFromDirection(FVector2D(-100, 0), 4, 10.f), 3);
		});

		It("centres each slice on its angle", [this]()
		{
			// With 4 slices, slice 0 covers -45..45 degrees around up.
			TestEqual(TEXT("Just left of up"), RadialMenu::IndexFromDirection(FVector2D(-40, -100), 4, 10.f), 0);
			TestEqual(TEXT("Just right of up"), RadialMenu::IndexFromDirection(FVector2D(40, -100), 4, 10.f), 0);
			TestEqual(TEXT("Up-right past 45"), RadialMenu::IndexFromDirection(FVector2D(100, -40), 4, 10.f), 1);
		});

		It("chooses nothing in the dead zone or without slices", [this]()
		{
			TestEqual(TEXT("Dead zone"), RadialMenu::IndexFromDirection(FVector2D(3, 3), 4, 10.f), INDEX_NONE);
			TestEqual(TEXT("No slices"), RadialMenu::IndexFromDirection(FVector2D(0, -100), 0, 10.f), INDEX_NONE);
			TestEqual(TEXT("One slice everywhere"), RadialMenu::IndexFromDirection(FVector2D(0, 100), 1, 10.f), 0);
		});
	});
}

#endif
