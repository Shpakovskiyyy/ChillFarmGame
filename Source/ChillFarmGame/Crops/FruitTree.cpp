#include "FruitTree.h"

namespace FruitTree
{
	void NextDay(FFruitTreeState& InOutTree, bool bInSeason)
	{
		++InOutTree.Age;
		if (InOutTree.Age < MatureAge) return;

		if (!bInSeason)
		{
			InOutTree.Fruit = 0;
			InOutTree.DaysSinceFruit = 0;
			return;
		}

		++InOutTree.DaysSinceFruit;
		if (InOutTree.DaysSinceFruit < DaysPerFruit) return;

		InOutTree.DaysSinceFruit = 0;
		InOutTree.Fruit = FMath::Min(InOutTree.Fruit + 1, MaxFruit);
	}

	int32 Pick(FFruitTreeState& InOutTree)
	{
		const int32 Taken = InOutTree.Fruit;
		InOutTree.Fruit = 0;
		return Taken;
	}
}
