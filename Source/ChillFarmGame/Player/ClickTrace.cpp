#include "ClickTrace.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Helpers/PCGHelpers.h"


bool ClickTrace::IsWild(const UPrimitiveComponent* InComponent)
{
	return InComponent && InComponent->ComponentHasTag(PCGHelpers::DefaultPCGTag);
}

bool ClickTrace::Trace(const UWorld& InWorld, const FVector& InStart, const FVector& InEnd, FCollisionQueryParams InParams, FHitResult& OutHit)
{
	// One component is all the trees of one kind in a part of the map, so this takes a few rounds at most.
	while (InWorld.LineTraceSingleByChannel(OutHit, InStart, InEnd, ECC_Visibility, InParams))
	{
		if (!IsWild(OutHit.GetComponent())) return true;
		InParams.AddIgnoredComponent(OutHit.GetComponent());
	}
	return false;
}
