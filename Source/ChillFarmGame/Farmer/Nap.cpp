#include "Nap.h"

namespace Nap
{
	int32 Restore(int32 InStamina, int32 InMinutes)
	{
		const int32 Slept = FMath::Max(InMinutes, 0);
		const int32 Gain = FMath::Min(Slept / MinutesPerStamina, MaxGain);
		return FMath::Min(InStamina + Gain, Stamina::Max);
	}
}
