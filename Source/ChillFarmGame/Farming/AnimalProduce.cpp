#include "AnimalProduce.h"

namespace AnimalProduce
{
	int32 EggsFor(int32 InHappiness, int32 InDay)
	{
		if (InDay < 1) return 0;

		const int32 Happiness = FMath::Clamp(InHappiness, 0, 100);
		if (Happiness >= HappyEggMin) return 1;
		if (Happiness >= AlternateEggMin) return (InDay % 2 == 0) ? 1 : 0;
		return 0;
	}
}
