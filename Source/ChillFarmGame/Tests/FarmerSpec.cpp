// Specs for the farmer: the inventory, what each tool does, energy, the save of all that, and the
// geometry of the radial menu. No world needed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropType.h"
#include "FarmInventory.h"
#include "FarmSaveGame.h"
#include "FarmTool.h"
#include "FarmerComponent.h"
#include "RadialMenuWidget.h"
#include "TileFarming.h"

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

			const TArray<const UCropType*> Seeds = Inventory.GetSeedCrops();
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

			const FTileData Grass = MakeFarmTile(ETileType::Grass);
			const FTileData Farmland = MakeFarmTile(ETileType::Farmland);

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

			const TArray<FFarmToolSlot> Slots = Farmer->GetToolSlots();
			TestEqual(TEXT("Slots"), Slots.Num(), 4);
			TestTrue(TEXT("Hand, hoe, can"), Slots.Num() == 4 && Slots[0].Tool == EFarmTool::Hand && Slots[1].Tool == EFarmTool::Hoe && Slots[2].Tool == EFarmTool::WateringCan);
			TestTrue(TEXT("Carrot seeds last"), Slots.Num() == 4 && Slots[3] == FFarmToolSlot::MakeSeeds(Carrot));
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

		It("spends energy per action and refuses when too tired", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->RefillEnergy();
			const float Full = Farmer->GetEnergy();
			const float TillCost = Farmer->GetEnergyCost(TileFarming::EFarmAction::Till);
			TestTrue(TEXT("Tilling costs something"), TillCost > 0.f);

			TestTrue(TEXT("Till"), Farmer->SpendEnergy(TileFarming::EFarmAction::Till));
			TestEqual(TEXT("After one till"), Farmer->GetEnergy(), Full - TillCost);

			while (Farmer->CanAfford(TileFarming::EFarmAction::Till)) Farmer->SpendEnergy(TileFarming::EFarmAction::Till);
			const float Left = Farmer->GetEnergy();
			TestFalse(TEXT("Too tired"), Farmer->SpendEnergy(TileFarming::EFarmAction::Till));
			TestEqual(TEXT("Nothing taken"), Farmer->GetEnergy(), Left);

			Farmer->RefillEnergy();
			TestEqual(TEXT("Refilled"), Farmer->GetEnergy(), Full);
		});

		It("saves and restores the inventory, energy and tool", [this]()
		{
			// The class default object resolves from its path, like a crop asset would.
			const UCropType* Placeholder = GetDefault<UCropType>();
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->RefillEnergy();
			Farmer->AddItem(EItemKind::Seed, Placeholder, 7);
			Farmer->AddItem(EItemKind::Produce, Placeholder, 3);
			Farmer->SelectSlot(FFarmToolSlot::MakeSeeds(Placeholder));
			Farmer->SpendEnergy(TileFarming::EFarmAction::Till);

			FSavedFarmer Saved;
			Farmer->CaptureTo(Saved);

			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->AddItem(EItemKind::Seed, NewObject<UCropType>(), 99);
			TestEqual(TEXT("Dropped"), Loaded->RestoreFrom(Saved), 0);
			TestEqual(TEXT("Seeds"), Loaded->GetInventory().Count(EItemKind::Seed, Placeholder), 7);
			TestEqual(TEXT("Produce"), Loaded->GetInventory().Count(EItemKind::Produce, Placeholder), 3);
			TestEqual(TEXT("Only the saved stacks"), Loaded->GetInventory().GetStacks().Num(), 2);
			TestEqual(TEXT("Energy"), Loaded->GetEnergy(), Farmer->GetEnergy());
			TestTrue(TEXT("Tool"), Loaded->GetSelectedSlot() == FFarmToolSlot::MakeSeeds(Placeholder));
		});

		It("drops saved items whose crop is gone", [this]()
		{
			FSavedFarmer Saved;
			FSavedItemStack& Stack = Saved.Items.AddDefaulted_GetRef();
			Stack.Crop = FSoftObjectPath(TEXT("/Game/Does/Not/Exist.Exist"));
			Stack.Count = 4;

			auto* Farmer = NewObject<UFarmerComponent>();
			TestEqual(TEXT("Dropped"), Farmer->RestoreFrom(Saved), 1);
			TestTrue(TEXT("Empty"), Farmer->GetInventory().IsEmpty());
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
