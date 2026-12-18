#include "VillageRank.h"

namespace VillageRank
{
	int32 Rank(int32 InReputation)
	{
		const TArray<int32>& Thresholds = RankThresholds();
		const int32 Clamped = FMath::Max(InReputation, 0);
		int32 Result = 0;
		for (int32 i = 0; i < Thresholds.Num(); ++i)
		{
			if (Clamped >= Thresholds[i]) Result = i;
		}
		return Result;
	}

	int32 ToNext(int32 InReputation)
	{
		const TArray<int32>& Thresholds = RankThresholds();
		const int32 Current = Rank(InReputation);
		if (Current >= Thresholds.Num() - 1) return 0;
		return Thresholds[Current + 1] - FMath::Max(InReputation, 0);
	}
}
