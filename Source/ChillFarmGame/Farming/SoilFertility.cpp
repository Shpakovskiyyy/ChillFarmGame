#include "SoilFertility.h"

namespace
{
	// Fertility and cap both live in 0..MaxFertility; anything outside is pulled in first.
	int32 ClampFertility(const int32 InValue)
	{
		return FMath::Clamp(InValue, 0, SoilFertility::MaxFertility);
	}
}

namespace SoilFertility
{
	int32 GetNightChange(const ECropDemand InDemand)
	{
		switch (InDemand)
		{
		case ECropDemand::Light:     return -1;
		case ECropDemand::Hungry:    return -3;
		case ECropDemand::Restoring: return 2;
		default:                      return 0;
		}
	}

	int32 AfterGrowthNight(const int32 InFertility, const ECropDemand InDemand, const int32 InCap)
	{
		const int32 Fertility = ClampFertility(InFertility);
		const int32 Change = GetNightChange(InDemand);
		if (Change >= 0)
		{
			// Raising holds at the cap, and never lowers a tile already above it.
			return FMath::Max(Fertility, FMath::Min(Fertility + Change, ClampFertility(InCap)));
		}
		// Draining ignores the cap and stops at 0.
		return FMath::Clamp(Fertility + Change, 0, MaxFertility);
	}

	int32 AfterCompost(const int32 InFertility, const int32 InCap)
	{
		const int32 Fertility = ClampFertility(InFertility);
		return FMath::Max(Fertility, FMath::Min(Fertility + CompostAmount, ClampFertility(InCap)));
	}
}
