#pragma once

#include "CoreMinimal.h"


// When an animal may appear or be taken away: never where the player could watch it happen.

// The camera, as far as that matters.
struct FFaunaViewpoint
{
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	// Degrees across.
	float FieldOfView = 90.f;
	// Width over height.
	float AspectRatio = 16.f / 9.f;
};

namespace FaunaView
{
	// The ground is drawn to about 80 m from the farmer, so nothing further is seen.
	inline constexpr float DrawnDistance = 8500.f;
	// Groups are put down this near the farmer at most.
	inline constexpr float AppearDistance = 6500.f;
	// Unseen and this far, a group is taken away; past ForgetDistance it goes however the camera looks.
	inline constexpr float RemoveDistance = 8500.f;
	inline constexpr float ForgetDistance = 11000.f;
	// A group on its way out is taken away this near already, once unseen.
	inline constexpr float LeftDistance = 2000.f;
	// Room around the frame, so nothing pops up at its very edge.
	inline constexpr float FrameMargin = 300.f;

	// Whether a point, or anything within InRadius of it, is in the picture.
	CHILLFARMGAME_API bool IsInView(const FFaunaViewpoint& InView, const FVector& InPoint, float InRadius);

	// Whether a group may be put down. InKeepOff is how near the farmer it must never appear; in a world seen
	// for the first time (a load, a night slept through) the camera does not matter.
	CHILLFARMGAME_API bool CanAppear(const FFaunaViewpoint& InView, const FVector& InFarmer, const FVector& InPoint, float InRadius,
		float InKeepOff, bool bInFirstSight);

	// Whether a group may be taken away. bInLeaving: it is on its way out.
	CHILLFARMGAME_API bool CanRemove(const FFaunaViewpoint& InView, const FVector& InFarmer, const FVector& InPoint, float InRadius,
		bool bInLeaving);
}
