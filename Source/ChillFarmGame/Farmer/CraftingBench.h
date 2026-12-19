#pragma once

#include "CoreMinimal.h"

#include "CraftBook.h"

class UFarmerComponent;
struct FFarmInventory;


// Makes recipes out of what the farmer carries. The sums are the Crafting rule's; this only counts the goods
// for it and moves the items.
namespace CraftingBench
{
	// The goods carried, by item id.
	CHILLFARMGAME_API TMap<FName, int32> GetCarried(const FFarmInventory& InInventory);

	// Everything the recipe needs is carried. False for a recipe with an empty item.
	CHILLFARMGAME_API bool CanCraft(const FFarmInventory& InInventory, const FCraftRecipe& InRecipe);

	// Takes the needs and gives the output, or does nothing.
	CHILLFARMGAME_API bool Craft(UFarmerComponent& InFarmer, const FCraftRecipe& InRecipe);

	// What is carried of each need: "Wood 3 / 5, Stone 5 / 5".
	CHILLFARMGAME_API FText DescribeNeeds(const FFarmInventory& InInventory, const FCraftRecipe& InRecipe);
}
