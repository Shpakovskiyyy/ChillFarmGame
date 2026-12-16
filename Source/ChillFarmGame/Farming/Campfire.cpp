#include "Campfire.h"

namespace CampfireRules
{
	// The one place the tunables live.
	inline constexpr int32 MinutesPerWood = 30;
	inline constexpr int32 MaxFuel = 240;
}

int32 FCampfire::AddWood(int32 InWood)
{
	if (InWood <= 0) return 0;

	// How many wood still fit under the cap.
	const int32 Used = FMath::Min(InWood, (CampfireRules::MaxFuel - Fuel) / CampfireRules::MinutesPerWood);
	Fuel = FMath::Min(Fuel + Used * CampfireRules::MinutesPerWood, CampfireRules::MaxFuel);
	return Used;
}

void FCampfire::Tick(int32 InMinutes)
{
	if (InMinutes <= 0) return;
	Fuel = FMath::Max(0, Fuel - InMinutes);
}
