#include "BreadOven.h"

namespace BreadOven
{
	int32 Loaves(int32 InFlour, int32 InWood)
	{
		const int32 Flour = FMath::Max(InFlour, 0);
		const int32 Wood = FMath::Max(InWood, 0);
		return FMath::Min3(Flour / FlourPerLoaf, Wood / WoodPerLoaf, MaxLoaves);
	}
}
