#include "LeafFall.h"

namespace LeafFall
{
	namespace
	{
		// The shape of the season, written once: flat, then a ramp, then flat, inside the season.
		constexpr int32 FirstDay = 1;
		constexpr int32 FlatEndDay = 7;      // last day of the low flat stretch
		constexpr float FlatAmount = 0.2f;
		constexpr int32 RampEndDay = 21;     // first day of the high flat stretch, amount is 1.0
		constexpr float FullAmount = 1.0f;
		constexpr int32 LastDay = 28;        // the season ends after this day
	}

	float Amount(int32 InAutumnDay)
	{
		if (InAutumnDay < FirstDay || InAutumnDay > LastDay) return 0.f;
		if (InAutumnDay <= FlatEndDay) return FlatAmount;
		if (InAutumnDay >= RampEndDay) return FullAmount;

		// Straight line from (FlatEndDay, FlatAmount) to (RampEndDay, FullAmount).
		const float Span = static_cast<float>(RampEndDay - FlatEndDay);
		return FlatAmount + static_cast<float>(InAutumnDay - FlatEndDay) * (FullAmount - FlatAmount) / Span;
	}
}
