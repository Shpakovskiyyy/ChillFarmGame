#include "StationRecipes.h"

namespace StationRecipes
{
	namespace
	{
		// The fixed recipes: Flour (Wheat -> Flour), Bread (Flour -> Bread), Butter
		// (Milk -> Butter), Cheese (Milk -> Cheese), Cider (Apple -> Cider), Jam
		// (Berry -> Jam).
		const FStationRecipe Table[] = {
			{ TEXT("Flour"),  TEXT("Wheat"), 1, TEXT("Flour"),  1, 30   },
			{ TEXT("Bread"),  TEXT("Flour"), 2, TEXT("Bread"),  1, 90   },
			{ TEXT("Butter"), TEXT("Milk"),  1, TEXT("Butter"), 1, 60   },
			{ TEXT("Cheese"), TEXT("Milk"),  2, TEXT("Cheese"), 1, 1440 },
			{ TEXT("Cider"),  TEXT("Apple"), 3, TEXT("Cider"),  1, 180  },
			{ TEXT("Jam"),    TEXT("Berry"), 4, TEXT("Jam"),     1, 120  },
		};
	}

	const FStationRecipe* Find(const FName& InRecipe)
	{
		for (const FStationRecipe& Recipe : Table)
			if (Recipe.Recipe == InRecipe) return &Recipe;
		return nullptr;
	}
}
