#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;


// How far a held thing is from the body in the evaluated pose, measured vertex by vertex on the skinned meshes. For
// specs and checks in a running game: it reads mesh data on the CPU, which a shipped game does not keep.
namespace FarmerClearance
{
#if !UE_BUILD_SHIPPING
	// cm from the nearest vertex of InThing to the surface of InBody's parts, negative inside them. InHolding is the
	// arm that holds it ("_l" or "_r"), which is left out. TNumericLimits<float>::Max() when nothing is near.
	CHILLFARMGAME_API float Gap(const UStaticMeshComponent& InThing, TConstArrayView<USkeletalMeshComponent*> InBody,
		const FString& InHolding);
#endif
}
