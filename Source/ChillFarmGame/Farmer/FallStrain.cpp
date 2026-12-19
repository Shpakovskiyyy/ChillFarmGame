#include "FallStrain.h"

namespace FallStrain
{
	int32 Loss(int32 InLevels)
	{
		const int32 PaidLevels = FMath::Max(0, InLevels - 1);
		return FMath::Min(PaidLevels * LevelCost, MaxLoss);
	}
}
