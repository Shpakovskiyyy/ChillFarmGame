#pragma once

#include "CoreMinimal.h"

class UPlaceableType;


// One engine shape of a placeholder look. Engine shapes are 100 units wide with the pivot in the middle.
struct FPlaceableShape
{
	const TCHAR* Mesh = nullptr;
	FVector Location = FVector::ZeroVector;
	FVector Scale = FVector::OneVector;
	FColor Color = FColor::White;
};


// What placed things look like until there is art: a few engine shapes on a tile of 100 units, Z up from its top.
// The things on the ground and the ghost in the player's hand both use it.
namespace PlaceableShapes
{
	inline constexpr const TCHAR* MaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	// For fences and gates the shapes face yaw 0 of their FenceShape; InFenceMask is the neighbours they join.
	TArray<FPlaceableShape> Get(const UPlaceableType& InType, uint8 InFenceMask, bool bInLit, uint8 InTreeStage = 0);

	// How far to turn all of them around the tile's middle.
	int32 GetYaw(const UPlaceableType& InType, uint8 InFenceMask);
}
