#include "Milestones.h"

namespace Milestones
{
	static constexpr int32 Thresholds[] = { 1000, 5000, 20000, 100000 };

	int32 GetReached(int32 InTotalEarned)
	{
		int32 Reached = 0;
		for (const int32 Threshold : Thresholds)
		{
			if (InTotalEarned >= Threshold) ++Reached;
		}
		return Reached;
	}

	int32 GetNext(int32 InTotalEarned)
	{
		for (const int32 Threshold : Thresholds)
		{
			if (InTotalEarned < Threshold) return Threshold;
		}
		return 0;
	}
}
