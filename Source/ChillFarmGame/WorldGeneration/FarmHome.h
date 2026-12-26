#pragma once

#include "CoreMinimal.h"

#include "FarmHome.generated.h"


// Where a farm has its home, when that is not what the map would pick today: a farm from before every farm went to a
// farm region keeps the home it had (D86). The map is laid out around it, so it is decided before generation and
// saved with the farm. Unset for every other farm.
USTRUCT()
struct FFarmHome
{
	GENERATED_BODY()

	// The level's picked farm site (its north-west tile), NoneValue when the level picks none.
	UPROPERTY()
	FIntPoint Site = FIntPoint::NoneValue;

	// The tile of the level's PlayerStart, where the home is without a picked site.
	UPROPERTY()
	FIntPoint Start = FIntPoint::NoneValue;

	// The fields the farm had when it was first loaded onto regions. No road is laid over them while there is a way
	// round, and no village building stands on them.
	UPROPERTY()
	TArray<FIntPoint> Fields;

	bool IsSet() const { return Site != FIntPoint::NoneValue || Start != FIntPoint::NoneValue; }

	bool operator==(const FFarmHome& Other) const { return Site == Other.Site && Start == Other.Start && Fields == Other.Fields; }
};
