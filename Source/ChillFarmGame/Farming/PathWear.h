#pragma once

#include "CoreMinimal.h"

// How worn a path tile is. Walking adds wear, the night takes some back, so a heavily used path stays
// worn but an abandoned one heals. Plain rules on a number: the tile state lives elsewhere.
namespace PathWear
{
	// A step adds this much wear, never above the maximum.
	inline constexpr int32 StepWear = 1;

	// A night takes this much wear back, never below the minimum.
	inline constexpr int32 NightWear = 2;

	// The wear at or above which a tile counts as trodden.
	inline constexpr int32 TroddenThreshold = 20;

	// The most wear a tile can hold.
	inline constexpr int32 MaxWear = 100;

	// The least wear a tile can hold.
	inline constexpr int32 MinWear = 0;

	// The wear after one step on the tile: wear plus one, never above MaxWear.
	CHILLFARMGAME_API int32 AfterStep(int32 InWear);

	// The wear after a night: wear minus NightWear, never below MinWear.
	CHILLFARMGAME_API int32 AfterNight(int32 InWear);

	// Whether the tile counts as a worn path: wear at or above the TroddenThreshold.
	CHILLFARMGAME_API bool IsTrodden(int32 InWear);
}
