#include "MealEnergy.h"

namespace MealEnergy
{
	int32 Energy(int32 InIngredients, bool bCooked)
	{
		const int32 Count = FMath::Clamp(InIngredients, 0, MaxIngredients);
		int32 Result = Count * EnergyPerIngredient;
		if (bCooked)
		{
			Result *= 2;
		}
		return Result;
	}
}
