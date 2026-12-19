#include "FishSize.h"

namespace FishSize
{
	int32 Centimetres(int32 InMin, int32 InMax, float InRoll)
	{
		const auto ClampedRoll = static_cast<double>(FMath::Clamp(InRoll, 0.f, 1.f));
		return InMin + FMath::FloorToInt(static_cast<float>((InMax - InMin) * ClampedRoll));
	}

	bool IsTrophy(int32 InSize, int32 InMax)
	{
		// size * 100 >= max * percent, written so both sides stay whole numbers.
		return InSize * 100 >= InMax * TrophyPercent;
	}
}
