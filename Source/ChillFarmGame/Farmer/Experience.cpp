#include "Experience.h"

namespace Experience
{
	// One step in the level cost: level L needs XpPerLevel * L * (L - 1) total XP.
	inline constexpr int32 XpPerLevel = 50;

	int32 LevelFor(int32 InXp)
	{
		const int32 Xp = FMath::Max(InXp, 0);
		int32 Level = 1;
		// Level L costs XpPerLevel * L * (L - 1) total XP; step up while the next level's cost is met.
		while (Level < MaxLevel && XpPerLevel * (Level + 1) * Level <= Xp) ++Level;
		return Level;
	}

	int32 XpToNext(int32 InXp)
	{
		const int32 Xp = FMath::Max(InXp, 0);
		const int32 Level = LevelFor(Xp);
		if (Level >= MaxLevel) return 0;
		return XpPerLevel * (Level + 1) * Level - Xp;
	}
}
