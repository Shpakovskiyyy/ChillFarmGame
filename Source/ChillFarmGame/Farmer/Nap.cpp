#include "Nap.h"

namespace Nap
{
	int32 Restore(int32 InStamina, int32 InMinutes)
	{
		const int32 Minutes = FMath::Max(InMinutes, 0);
		const int32 Gain = FMath::Min(Minutes / MinutesPerStamina, MaxGain);
		return FMath::Min(InStamina + Gain, Stamina::Max);
	}
}
