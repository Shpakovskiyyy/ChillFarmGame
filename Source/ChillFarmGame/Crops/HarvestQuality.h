#pragma once

#include "CoreMinimal.h"

#include "HarvestQuality.generated.h"

// The quality of a harvested crop and what it sells for. Pure rules: they take the state of the
// crop and return a result, and never touch the world. Worst first. Saved by name.
UENUM(BlueprintType)
enum class EHarvestQuality : uint8 { Poor, Normal, Good };

namespace HarvestQuality
{
	// Health below PoorHealth is Poor quality, GoodHealth and above is Good, else Normal.
	inline constexpr int32 GoodHealth = 90;
	inline constexpr int32 PoorHealth = 50;

	// The quality of one harvest: health decides the step, overripe drops one step (Poor stays Poor).
	CHILLFARMGAME_API EHarvestQuality Get(int32 InHealth, bool bInOverripe);

	// What one unit sells for: Poor 75 percent, Normal 100 percent, Good 125 percent of base,
	// halves up, at least 1 when the base is above 0, else 0.
	CHILLFARMGAME_API int32 GetPrice(int32 InBasePrice, EHarvestQuality InQuality);
}
