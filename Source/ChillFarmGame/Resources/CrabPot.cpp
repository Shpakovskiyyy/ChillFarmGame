#include "CrabPot.h"

namespace CrabPot
{
	constexpr int32 BaitPerDay = 1;
	constexpr int32 CrabsPerDay = 1;
	constexpr int32 PotCapacity = 5;

	int32 Crabs(int32 InDays, int32 InBait)
	{
		const auto Days = FMath::Max(InDays, 0);
		const auto Bait = FMath::Max(InBait, 0);
		return FMath::Min(Days * CrabsPerDay, FMath::Min(Bait * BaitPerDay, PotCapacity));
	}

	int32 BaitLeft(int32 InDays, int32 InBait)
	{
		const auto Days = FMath::Max(InDays, 0);
		const auto Bait = FMath::Max(InBait, 0);
		return FMath::Max(Bait - Days * BaitPerDay, 0);
	}
}
