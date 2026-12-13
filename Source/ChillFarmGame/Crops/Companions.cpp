#include "Companions.h"

namespace Companions
{
	float GetGrowthMultiplier(FName InCrop, TConstArrayView<FName> InNeighbours, TConstArrayView<FCompanionPair> InPairs)
	{
		TSet<FName> Companions;
		for (const FName& Neighbour : InNeighbours)
		{
			if (Neighbour.IsNone()) continue;
			for (const auto& Pair : InPairs)
			{
				const bool bMatches = (Pair.A == InCrop && Pair.B == Neighbour) || (Pair.A == Neighbour && Pair.B == InCrop);
				if (bMatches)
				{
					Companions.Add(Neighbour);
					break;
				}
			}
		}

		const float Bonus = FMath::Min(static_cast<float>(Companions.Num()) * BonusPerKind, MaxBonus);
		return 1.f + Bonus;
	}
}
