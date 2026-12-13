#pragma once

#include "CoreMinimal.h"
#include "WindGustRules.h"


// One painted line of a gust, in the gust's own flat plane: x runs downwind, y across the wind, in the
// units the shapes were drawn in (UnitsToCm).
struct FWindGustLineShape
{
	float Width = 1.f;
	float Opacity = 0.5f;

	// A start point, then three points (two controls and the end) for each cubic.
	TArray<FVector2D> Path;

	FColor Tint = FColor(0xE7, 0xD4, 0xB6);

	// The first cubic of the curl, counted from zero; the curl variation scales from there on.
	int32 CurlSegment = INDEX_NONE;

	// Share of the length where a dry channel starts to open in the stroke. 1 stays whole.
	float Split = 1.f;

	// Painted stretches as shares of the length (x from, y to). Empty is one unbroken line.
	TArray<FVector2D> Dashes;
};


struct FWindGustDesign
{
	const TCHAR* Name = TEXT("");
	bool bRare = false;
	TArray<FWindGustLineShape> Lines;
};


// A line sampled at even steps, ready to be built into a ribbon.
struct FWindGustLine
{
	TArray<FVector2D> Points;
	float Length = 0.f;
};


// The 13 gust shapes and how one becomes a centre line.
namespace WindGustShapes
{
	inline constexpr float UnitsToCm = 5.f;

	// The shapes of a tier, in the order the rules' bags count them.
	const TArray<FWindGustDesign>& GetPool(EWindGustTier InTier);

	// How ragged the brush edge is.
	float GetRoughness(EWindGustTier InTier);

	// The line's centre in cm, with this spawn's size (InScale), bend, curl, slope and mirroring.
	FWindGustLine BuildLine(const FWindGustLineShape& InShape, const FWindGustVariation& InVariation, float InScale);
}
