#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"

struct FHitResult;
class UPrimitiveComponent;
class UWorld;

// What a click lands on when it is meant for a thing: a station, an animal, something placed. The view opens trees and
// rocks at the cursor (D39), so a click goes through them like the tools' does. Buildings and the ground still stop it.
namespace ClickTrace
{
	// Whether the world fill put it there: a tree, a rock, a bush.
	CHILLFARMGAME_API bool IsWild(const UPrimitiveComponent* InComponent);
	// The first thing on the line that is not wild.
	CHILLFARMGAME_API bool Trace(const UWorld& InWorld, const FVector& InStart, const FVector& InEnd, FCollisionQueryParams InParams, FHitResult& OutHit);
}
