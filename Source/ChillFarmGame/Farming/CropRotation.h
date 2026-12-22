#pragma once

#include "CoreMinimal.h"

// Rotation penalty: planting the same crop on a tile again and again grows it a little slower, so
// rotating crops keeps a tile fast. A pure rule over one small memory per tile, which
// UCropSubsystem keeps.
namespace CropRotation
{
	// The growth lost per repeat, as a fraction.
	inline constexpr float PenaltyPerRepeat = 0.05f;

	// Repeats past this no longer add penalty.
	inline constexpr int32 MaxRepeats = 3;

	// What a tile was planted with last: the crop and how many times in a row it repeats.
	struct FRotationMemory
	{
		FName LastCrop;
		int32 Repeats = 0;
	};

	// Records a planting: the same crop as last raises the repeats up to MaxRepeats, another crop
	// resets them. NAME_None changes nothing.
	CHILLFARMGAME_API void Plant(FRotationMemory& InOutMemory, FName InCrop);

	// The growth multiplier for this memory: 1 - Repeats * PenaltyPerRepeat.
	CHILLFARMGAME_API float GetGrowthMultiplier(const FRotationMemory& InMemory);
}
