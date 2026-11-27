#pragma once

#include "CoreMinimal.h"


// A coloured patch over one tile. Corners in world space, north-west first, clockwise seen from above,
// so a slope's patch can follow its surface.
struct FTileOverlayQuad
{
	FVector Corners[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	FColor Color = FColor::White;
};

struct FTileOverlayLine
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FColor Color = FColor::White;
	float Thickness = 2.f;
};

// Everything the Tile Inspector draws over the map besides the selection box: per-tile fields and
// farm site outlines.
struct FTileOverlayData
{
	TArray<FTileOverlayQuad> Quads;
	TArray<FTileOverlayLine> Lines;

	bool IsEmpty() const { return Quads.IsEmpty() && Lines.IsEmpty(); }
};
