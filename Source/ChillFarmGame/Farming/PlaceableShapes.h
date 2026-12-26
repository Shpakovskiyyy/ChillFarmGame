#pragma once

#include "CoreMinimal.h"

class UPlaceableType;


// One piece of a thing's look: a finished model (FarmModels), or an engine shape while there is none. Engine shapes are 100
// units wide with the pivot in the middle.
struct FPlaceableShape
{
	const TCHAR* Mesh = nullptr;
	FVector Location = FVector::ZeroVector;
	FVector Scale = FVector::OneVector;
	FColor Color = FColor::White;
	// Shines on its own while the thing is lit by the night (a lamp post's lantern).
	bool bGlows = false;
	// Turned around itself.
	double Yaw = 0.0;
	// A model with a painted material of its own: Color is not used.
	bool bPainted = false;
	// Always shines, in its Color (a campfire's flame).
	bool bBurns = false;
};


// What placed things look like: a few pieces on a tile of 100 units, Z up from its top.
// The things on the ground and the ghost in the player's hand both use it.
namespace PlaceableShapes
{
	inline constexpr const TCHAR* MaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	// For fences and gates the shapes face yaw 0 of their FenceShape; InFenceMask is the neighbours they join.
	TArray<FPlaceableShape> Get(const UPlaceableType& InType, uint8 InFenceMask, bool bInLit, uint8 InTreeStage = 0);

	// A plain fence, for those that are part of the world and nobody can pick up.
	TArray<FPlaceableShape> GetFence(uint8 InFenceMask);

	// How far to turn all of them around the tile's middle.
	int32 GetYaw(const UPlaceableType& InType, uint8 InFenceMask);
}
