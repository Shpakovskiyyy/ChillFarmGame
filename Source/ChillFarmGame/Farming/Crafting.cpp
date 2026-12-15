#include "Crafting.h"

namespace Crafting
{
	// Entries for the same item add up; entries with a count of 0 or less are dropped.
	static TMap<FName, int32> SumNeeds(const TArray<FCraftIngredient>& InNeeds)
	{
		TMap<FName, int32> Totals;
		for (const FCraftIngredient& Need : InNeeds)
		{
			if (Need.Count <= 0) continue;
			Totals.FindOrAdd(Need.Item) += Need.Count;
		}
		return Totals;
	}

	bool CanCraft(const TMap<FName, int32>& InHave, const TArray<FCraftIngredient>& InNeeds)
	{
		const TMap<FName, int32> Totals = SumNeeds(InNeeds);
		for (const TPair<FName, int32>& Pair : Totals)
		{
			const int32* Have = InHave.Find(Pair.Key);
			if (!Have || *Have < Pair.Value) return false;
		}
		return true;
	}

	bool Craft(TMap<FName, int32>& InOutHave, const TArray<FCraftIngredient>& InNeeds)
	{
		if (!CanCraft(InOutHave, InNeeds)) return false;

		const TMap<FName, int32> Totals = SumNeeds(InNeeds);
		for (const TPair<FName, int32>& Pair : Totals)
		{
			int32& Have = InOutHave[Pair.Key];
			Have -= Pair.Value;
			if (Have <= 0) InOutHave.Remove(Pair.Key);
		}
		return true;
	}
}
