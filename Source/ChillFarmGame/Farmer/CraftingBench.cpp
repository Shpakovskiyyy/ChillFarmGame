#include "CraftingBench.h"

#include "Crafting.h"
#include "FarmerComponent.h"
#include "ItemType.h"

#define LOCTEXT_NAMESPACE "CraftingBench"


namespace CraftingBenchPrivate
{
	bool IsComplete(const FCraftRecipe& InRecipe)
	{
		return InRecipe.Output && InRecipe.OutputCount > 0 && !InRecipe.Needs.ContainsByPredicate([](const FCraftNeed& InNeed) { return !InNeed.Item; });
	}

	TArray<FCraftIngredient> GetIngredients(const FCraftRecipe& InRecipe)
	{
		TArray<FCraftIngredient> Ingredients;
		for (const auto& Need : InRecipe.Needs) Ingredients.Add({ Need.Item->GetItemId(), Need.Count });
		return Ingredients;
	}
}


namespace CraftingBench
{
	TMap<FName, int32> GetCarried(const FFarmInventory& InInventory)
	{
		TMap<FName, int32> Carried;
		for (const auto* Item : InInventory.GetGoods()) Carried.FindOrAdd(Item->GetItemId()) += InInventory.Count(FItemKey::OfGoods(Item));
		return Carried;
	}

	bool CanCraft(const FFarmInventory& InInventory, const FCraftRecipe& InRecipe)
	{
		using namespace CraftingBenchPrivate;
		return IsComplete(InRecipe) && Crafting::CanCraft(GetCarried(InInventory), GetIngredients(InRecipe));
	}

	bool Craft(UFarmerComponent& InFarmer, const FCraftRecipe& InRecipe)
	{
		if (!CanCraft(InFarmer.GetInventory(), InRecipe)) return false;

		for (const auto& Need : InRecipe.Needs)
		{
			// By id, so an item carried from another book counts too.
			int32 Left = FMath::Max(0, Need.Count);
			for (const auto* Item : InFarmer.GetInventory().GetGoods())
			{
				if (Left <= 0 || Item->GetItemId() != Need.Item->GetItemId()) continue;
				const auto Key = FItemKey::OfGoods(Item);
				const int32 Taken = FMath::Min(Left, InFarmer.GetInventory().Count(Key));
				InFarmer.RemoveItem(Key, Taken);
				Left -= Taken;
			}
		}
		InFarmer.AddItem(FItemKey::OfGoods(InRecipe.Output), InRecipe.OutputCount);
		return true;
	}

	FText DescribeNeeds(const FFarmInventory& InInventory, const FCraftRecipe& InRecipe)
	{
		const auto Carried = GetCarried(InInventory);
		TArray<FText> Parts;
		for (const auto& Need : InRecipe.Needs)
		{
			if (!Need.Item) continue;
			Parts.Add(FText::Format(LOCTEXT("Need", "{0} {1} / {2}"), Need.Item->DisplayName,
				FText::AsNumber(Carried.FindRef(Need.Item->GetItemId())), FText::AsNumber(Need.Count)));
		}
		return FText::Join(LOCTEXT("NeedSeparator", ", "), Parts);
	}
}

#undef LOCTEXT_NAMESPACE
