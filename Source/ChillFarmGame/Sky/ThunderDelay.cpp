#include "ThunderDelay.h"

namespace ThunderDelay
{
	float Seconds(float InMetres)
	{
		return FMath::Max(0.f, InMetres) / SpeedOfSoundMetresPerSecond;
	}

	bool IsClose(float InMetres)
	{
		return InMetres < CloseMetres;
	}
}
