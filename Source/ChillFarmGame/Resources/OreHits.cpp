#include "OreHits.h"

namespace OreHits
{
	int32 Hits(int32 InSize, int32 InPickTier)
	{
		const int32 Size = FMath::Clamp(InSize, MinStep, MaxStep);
		const int32 Tier = FMath::Clamp(InPickTier, MinStep, MaxStep);
		return FMath::Max(BaseHits * Size - HitsPerTier * (Tier - MinStep), 1);
	}
}
