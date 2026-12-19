#include "Lottery.h"

namespace Lottery
{
	int32 Prize(int32 InMatches)
	{
		const int32 Clamped = FMath::Max(InMatches, 0);
		if (Clamped >= UE_ARRAY_COUNT(PrizeTable)) return 0;
		return PrizeTable[Clamped];
	}
}
