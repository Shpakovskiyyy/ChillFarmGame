#include "ChopHits.h"

namespace ChopHits
{
	int32 Get(int32 InToughness, int32 InToolLevel)
	{
		if (InToughness <= 0) return 0;
		const int32 Power = 1 + FMath::Max(InToolLevel, 0);
		return FMath::DivideAndRoundUp(InToughness, Power);
	}
}
