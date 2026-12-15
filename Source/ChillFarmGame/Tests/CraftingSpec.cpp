// Crafting from ingredients.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Crafting.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCraftingSpec, "ChillFarmGame.Farming.Crafting", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCraftingSpec)

void FCraftingSpec::Define()
{
	It("takes everything or nothing", [this]()
	{
		TMap<FName, int32> Have;
		Have.Add(TEXT("Wood"), 5);
		Have.Add(TEXT("Stone"), 2);

		const TArray<FCraftIngredient> Needs = { FCraftIngredient{ TEXT("Wood"), 3 }, FCraftIngredient{ TEXT("Stone"), 2 } };

		TestTrue(TEXT("CanCraft"), Crafting::CanCraft(Have, Needs));
		TestTrue(TEXT("Craft"), Crafting::Craft(Have, Needs));
		TestEq(*this, TEXT("Wood left"), Have.FindRef(TEXT("Wood")), 2);
		TestFalse(TEXT("Stone key removed"), Have.Contains(TEXT("Stone")));

		TestFalse(TEXT("Craft again"), Crafting::Craft(Have, Needs));
		TestEq(*this, TEXT("Wood unchanged"), Have.FindRef(TEXT("Wood")), 2);
	});

	It("adds entries for the same item", [this]()
	{
		TMap<FName, int32> Have = { { TEXT("Wood"), 2 } };

		const TArray<FCraftIngredient> TooMuch = { FCraftIngredient{ TEXT("Wood"), 1 }, FCraftIngredient{ TEXT("Wood"), 2 } };
		TestFalse(TEXT("Needs 3 of 2"), Crafting::CanCraft(Have, TooMuch));
		TestFalse(TEXT("Craft too much"), Crafting::Craft(Have, TooMuch));

		const TArray<FCraftIngredient> Enough = { FCraftIngredient{ TEXT("Wood"), 1 }, FCraftIngredient{ TEXT("Wood"), 1 } };
		TestTrue(TEXT("Needs 2 of 2"), Crafting::CanCraft(Have, Enough));
	});

	It("ignores entries with a count of 0 or less", [this]()
	{
		TMap<FName, int32> Have = { { TEXT("Iron"), 0 } };

		const TArray<FCraftIngredient> ZeroNeeds = { FCraftIngredient{ TEXT("Iron"), 0 } };
		TestTrue(TEXT("Iron 0"), Crafting::CanCraft(Have, ZeroNeeds));

		const TArray<FCraftIngredient> Empty = {};
		TestTrue(TEXT("Empty needs"), Crafting::CanCraft(Have, Empty));
		TestTrue(TEXT("Craft empty needs"), Crafting::Craft(Have, Empty));
		TestEq(*this, TEXT("Nothing removed"), Have.FindRef(TEXT("Iron")), 0);
	});
}

#endif
