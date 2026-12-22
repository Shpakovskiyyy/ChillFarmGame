// Specs for items that do not come from a crop: carrying, shipping and saving them, crafting them at the
// workbench and paying with them (Docs/CraftingPlan.md, stages 5, 7 and 15).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BuildingPayment.h"
#include "CraftBook.h"
#include "CraftingBench.h"
#include "CropType.h"
#include "FarmerComponent.h"
#include "FarmSaveGame.h"
#include "FarmStation.h"
#include "ItemRules.h"
#include "PlaceableType.h"
#include "ShippingSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace ItemsSpecPrivate
{
	FItemKey Goods(FName InId) { return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId)); }

	const FCraftRecipe* FindRecipe(FName InOutput)
	{
		return UCraftBook::Get().Recipes.FindByPredicate([InOutput](const FCraftRecipe& InRecipe) { return InRecipe.Output->GetItemId() == InOutput; });
	}
}


BEGIN_DEFINE_SPEC(FItemsSpec, "ChillFarmGame.Farming.Items", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FItemsSpec)

void FItemsSpec::Define()
{
	using namespace ItemsSpecPrivate;

	Describe("The craft book", [this]()
	{
		It("has every item once and complete recipes", [this]()
		{
			const auto& Book = UCraftBook::Get();
			TSet<FName> Ids;
			for (const UItemType* Item : Book.Items) Ids.Add(Item->GetItemId());
			TestEq(*this, TEXT("Ids are unique"), Ids.Num(), Book.Items.Num());
			TestEq(*this, TEXT("Recipes"), Book.Recipes.Num(), 10);
			for (const auto& Recipe : Book.Recipes) TestTrue(Recipe.Output->GetName(), Recipe.Output->IsA<UPlaceableType>() && !Recipe.Needs.IsEmpty());
			TestTrue(TEXT("Trees and rocks"), Book.FindGatherRule(TEXT("Oak")) && Book.FindGatherRule(TEXT("Rock")) && !Book.FindGatherRule(TEXT("Bush")));
		});

		It("does not put the default book's items into a new asset", [this]()
		{
			const auto* Book = NewObject<UCraftBook>();
			TestTrue(TEXT("Empty"), Book->Items.IsEmpty() && Book->Recipes.IsEmpty() && Book->GatherRules.IsEmpty());
		});
	});

	Describe("Carrying", [this]()
	{
		It("keeps goods apart from crops and refuses half an item", [this]()
		{
			const auto* Carrot = NewObject<UCropType>();
			FFarmInventory Inventory;
			Inventory.Add(Goods(UCraftBook::WoodId), 120);
			Inventory.Add(EItemKind::Produce, Carrot, 3);
			Inventory.Add(EItemKind::Preserves, Carrot, 2);
			TestEq(*this, TEXT("Wood in two stacks"), Inventory.GetStacks().Num(), 4);
			TestEq(*this, TEXT("Wood"), Inventory.Count(Goods(UCraftBook::WoodId)), 120);
			TestEq(*this, TEXT("Carrots"), Inventory.Count(EItemKind::Produce, Carrot), 3);
			TestFalse(TEXT("Not more than there is"), Inventory.Remove(Goods(UCraftBook::WoodId), 121));

			Inventory.Add(EItemKind::Goods, Carrot, 1);
			Inventory.Add(FItemKey::OfGoods(nullptr), 1);
			TestEq(*this, TEXT("Nothing added"), Inventory.GetStacks().Num(), 4);
		});

		It("weighs goods by their own weight", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(Goods(UCraftBook::WoodId), 10);
			Farmer->AddItem(EItemKind::Produce, NewObject<UCropType>(), 2);
			TestEqual(TEXT("10 x 0.5 + 2"), Farmer->GetCarriedLoad(), 7.f);
		});

		It("gives every thing to place a slot, and loses it with the last one", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(Goods(UCraftBook::WoodId), 10);
			Farmer->AddItem(Goods(TEXT("Fence")), 1);
			const auto Slot = Farmer->GetToolSlots().Last();
			TestTrue(TEXT("The fence, not the wood"), Slot.Tool == EFarmTool::Placeable && Slot.Item && Slot.Item->Kind == EPlaceableKind::Fence);

			Farmer->SelectSlot(Slot);
			TestTrue(TEXT("In hand"), Farmer->GetSelectedSlot() == Slot);
			Farmer->RemoveItem(Goods(TEXT("Fence")), 1);
			TestTrue(TEXT("Back to the hand"), Farmer->GetSelectedSlot().Tool == EFarmTool::Hand);
		});
	});

	Describe("Shipping", [this]()
	{
		It("leaves wood alone with Ship all, but ships it when asked", [this]()
		{
			auto* Carrot = NewObject<UCropType>();
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			FStationContext Context;
			Context.Farmer = Farmer;
			Context.Shipping = Shipping;
			Farmer->AddItem(Goods(UCraftBook::WoodId), 10);
			Farmer->AddItem(Goods(UCraftBook::HoneyId), 2);
			Farmer->AddItem(Goods(TEXT("Fence")), 5);
			Farmer->AddItem(EItemKind::Preserves, Carrot, 1);

			const auto Options = FarmStations::GetOptions(EFarmStationKind::ShippingBin, {}, Context);
			TestEq(*this, TEXT("Ship all, wood, honey, preserves; no fences"), Options.Num(), 4);
			TestEq(*this, TEXT("2 x 15 + carrot preserves at 100"), Options[0].Money, 130);
			TestTrue(TEXT("Ship all"), FarmStations::Do(Options[0], Context));
			TestEq(*this, TEXT("Wood stays"), Farmer->GetInventory().Count(Goods(UCraftBook::WoodId)), 10);
			TestEq(*this, TEXT("Fences stay"), Farmer->GetInventory().Count(Goods(TEXT("Fence"))), 5);
			TestEq(*this, TEXT("The bin"), Shipping->GetBinValue(), 130);

			TestTrue(TEXT("Ship the wood"), FarmStations::Do(Options[1], Context));
			TestEq(*this, TEXT("Sold"), Shipping->SellAll().Total, 150);
			TestFalse(TEXT("A fence has no price"), Shipping->Ship(Goods(TEXT("Fence")), 1));
		});

		It("names and prices preserves after their crop", [this]()
		{
			auto* Carrot = NewObject<UCropType>();
			Carrot->DisplayName = INVTEXT("Carrot");
			const auto Preserves = FItemKey::OfCrop(EItemKind::Preserves, Carrot);
			TestEqual(TEXT("Name"), ItemRules::GetName(Preserves).ToString(), FString(TEXT("Carrot preserves")));
			TestEq(*this, TEXT("2 x 25 + 50"), ItemRules::GetSellPrice(Preserves), 100);
		});
	});

	Describe("Saving", [this]()
	{
		It("keeps goods, preserves and the thing in hand through a written save", [this]()
		{
			const auto* Crop = GetDefault<UCropType>();
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(Goods(UCraftBook::WoodId), 7);
			Farmer->AddItem(Goods(TEXT("Gate")), 1);
			Farmer->AddItem(EItemKind::Preserves, Crop, 2);
			Farmer->SelectSlot(Farmer->GetToolSlots().Last());

			auto* Save = NewObject<UFarmSaveGame>();
			Farmer->CaptureTo(Save->Farmer);
			TArray<uint8> Bytes;
			TestTrue(TEXT("Written"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
			const auto* Read = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read"), Read)) return;

			auto* Loaded = NewObject<UFarmerComponent>();
			TestEq(*this, TEXT("Nothing dropped"), Loaded->RestoreFrom(Read->Farmer), 0);
			TestEq(*this, TEXT("Wood"), Loaded->GetInventory().Count(Goods(UCraftBook::WoodId)), 7);
			TestEq(*this, TEXT("Preserves"), Loaded->GetInventory().Count(EItemKind::Preserves, Crop), 2);
			TestTrue(TEXT("The gate in hand"), Loaded->GetSelectedSlot() == Farmer->GetSelectedSlot() && Loaded->GetSelectedSlot().Tool == EFarmTool::Placeable);
		});

		It("drops goods whose item type is gone", [this]()
		{
			TArray<FSavedItemStack> Stacks;
			auto& Gone = Stacks.AddDefaulted_GetRef();
			Gone.Kind = EItemKind::Goods;
			Gone.Count = 3;
			FFarmInventory Inventory;
			TestEq(*this, TEXT("Dropped"), FarmSave::LoadItems(Stacks, Inventory), 1);
			TestTrue(TEXT("Nothing carried"), Inventory.IsEmpty());
		});
	});

	Describe("Crafting", [this]()
	{
		It("takes everything or nothing", [this]()
		{
			const auto Wood = Goods(UCraftBook::WoodId);
			FCraftRecipe Recipe;
			Recipe.Output = const_cast<UItemType*>(Goods(TEXT("Fence")).Item);
			auto& Need = Recipe.Needs.AddDefaulted_GetRef();
			Need.Item = const_cast<UItemType*>(Wood.Item);
			Need.Count = 5;

			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(Wood, 4);
			TestFalse(TEXT("4 of 5"), CraftingBench::Craft(*Farmer, Recipe));
			TestEq(*this, TEXT("Nothing taken"), Farmer->GetInventory().Count(Wood), 4);
			TestEqual(TEXT("Says what is missing"), CraftingBench::DescribeNeeds(Farmer->GetInventory(), Recipe).ToString(), FString(TEXT("Wood 4 / 5")));

			Farmer->AddItem(Wood, 3);
			TestTrue(TEXT("7 of 5"), CraftingBench::Craft(*Farmer, Recipe));
			TestEq(*this, TEXT("2 left"), Farmer->GetInventory().Count(Wood), 2);
			TestEq(*this, TEXT("A fence"), Farmer->GetInventory().Count(Goods(TEXT("Fence"))), 1);

			// Two entries of 3 need 6.
			Recipe.Needs[0].Count = 3;
			Recipe.Needs.Add(FCraftNeed(Recipe.Needs[0]));
			Farmer->AddItem(Wood, 3);
			TestFalse(TEXT("5 of 6"), CraftingBench::Craft(*Farmer, Recipe));
			Farmer->AddItem(Wood, 1);
			TestTrue(TEXT("6 of 6"), CraftingBench::Craft(*Farmer, Recipe));
			TestEq(*this, TEXT("None left"), Farmer->GetInventory().Count(Wood), 0);
		});

		It("builds the sprinklers on each other at the workbench", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddItem(Goods(UCraftBook::WoodId), 5);
			Farmer->AddItem(Goods(UCraftBook::StoneId), 90);
			TestTrue(TEXT("The first"), CraftingBench::Craft(*Farmer, *FindRecipe(TEXT("Sprinkler1"))));
			TestTrue(TEXT("The second"), CraftingBench::Craft(*Farmer, *FindRecipe(TEXT("Sprinkler2"))));
			TestTrue(TEXT("The third"), CraftingBench::Craft(*Farmer, *FindRecipe(TEXT("Sprinkler3"))));
			TestTrue(TEXT("Only the third is left"), Farmer->GetInventory().GetStacks().Num() == 1 && Farmer->GetInventory().Has(Goods(TEXT("Sprinkler3"))));
		});

		It("offers recipes at the workbench, grey without the goods", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			FStationContext Context;
			Context.Farmer = Farmer;
			const auto IsFence = [](const FStationOption& InOption) { return InOption.Verb == EStationVerb::Craft && InOption.Recipe.Output->GetItemId() == TEXT("Fence"); };

			auto Options = FarmStations::GetOptions(EFarmStationKind::Workbench, {}, Context);
			TestTrue(TEXT("A tap still repairs"), Options[0].Verb == EStationVerb::Repair);
			TestFalse(TEXT("No wood"), Options.FindByPredicate(IsFence)->bEnabled);

			Farmer->AddItem(Goods(UCraftBook::WoodId), 1);
			Options = FarmStations::GetOptions(EFarmStationKind::Workbench, {}, Context);
			TestTrue(TEXT("Craft it"), FarmStations::Do(*Options.FindByPredicate(IsFence), Context));
			TestTrue(TEXT("Carried"), Farmer->GetInventory().Has(Goods(TEXT("Fence"))));
		});
	});

	Describe("Paying for a building", [this]()
	{
		It("takes gold and wood together or nothing", [this]()
		{
			const auto Wood = Goods(UCraftBook::WoodId);
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(1000 - Farmer->GetMoney());
			Farmer->AddItem(Wood, 149);
			TestFalse(TEXT("One wood short"), BuildingPayment::Pay(*Farmer, 1));
			TestTrue(TEXT("Nothing taken"), Farmer->GetMoney() == 1000 && Farmer->GetInventory().Count(Wood) == 149);

			Farmer->AddItem(Wood, 1);
			TestTrue(TEXT("Paid"), BuildingPayment::Pay(*Farmer, 1));
			TestTrue(TEXT("Both taken"), Farmer->GetMoney() == 0 && Farmer->GetInventory().Count(Wood) == 0);
			TestFalse(TEXT("No such tier"), BuildingPayment::Pay(*Farmer, 4));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
