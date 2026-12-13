#include "MoonPhaseName.h"

namespace MoonPhaseNames
{
	EMoonPhaseName Get(float InPhase01)
	{
		// FMath::Frac wraps any phase, also negative ones, into 0..1. Eight names per cycle; the
		// rounding keeps each name near the middle of its slice, so 0.5 lands on Full.
		const float Wrapped = FMath::Frac(InPhase01);
		const int32 Index = (FMath::FloorToInt32(Wrapped * 8.f + 0.5f) + 8) % 8;
		return static_cast<EMoonPhaseName>(Index);
	}
}
