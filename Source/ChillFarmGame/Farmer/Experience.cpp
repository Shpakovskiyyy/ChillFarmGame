#include "Experience.h"

namespace Experience
{
	int32 LevelFor(int32 InXp)
	{
		const int32 Xp = FMath::Max(InXp, 0);
		int32 Level = 1;
		// Level L costs 50 * L * (L - 1) total XP; step up while the next level's cost is met.
		while (Level < MaxLevel && 50 * (Level + 1) * Level <= Xp) ++Level;
		return Level;
	}

	int32 XpToNext(int32 InXp)
	{
		const int32 Xp = FMath::Max(InXp, 0);
		const int32 Level = LevelFor(Xp);
		if (Level >= MaxLevel) return 0;
		return 50 * (Level + 1) * Level - Xp;
	}
}
