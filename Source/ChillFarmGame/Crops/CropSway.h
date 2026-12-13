#pragma once

#include "CoreMinimal.h"

// How far a crop leans in the wind, for the material later. Nothing in the game uses it yet.
namespace CropSway
{
	// Wind speed at or below which the strength is 0.
	inline constexpr float CalmSpeed = 100.f;

	// Wind speed at or above which the strength is 1.
	inline constexpr float FullSpeed = 900.f;

	// How far a crop leans at full strength and full growth, in centimetres.
	inline constexpr float MaxSwayCm = 8.f;

	// Wind strength is 0 at CalmSpeed or less, 1 at FullSpeed or more, linear between.
	// Amplitude is strength * MaxSwayCm * growth, growth clamped to 0..1.
	CHILLFARMGAME_API float GetAmplitude(float InWindSpeed, float InGrowth01);
}
