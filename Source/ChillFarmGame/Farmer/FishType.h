#pragma once

#include "CoreMinimal.h"

#include "EBiomeType.h"
#include "ItemType.h"

#include "FishType.generated.h"


// A kind of fish: an item that also says where it bites and how long it gets.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UFishType : public UItemType
{
	GENERATED_BODY()

public:
	// The Asset Manager knows every item as an ItemType, whatever its class.
	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("ItemType"), GetFName()); }

	int32 GetBiteWeight(EBiomeType InBiome) const { return BiomeWeights.FindRef(InBiome); }

public:
	// How often it bites, against the other fish, by the biome of the shore the farmer stands on. Not listed:
	// never there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish")
	TMap<EBiomeType, int32> BiomeWeights;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish", meta = (ClampMin = "1"))
	int32 MinCm = 20;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fish", meta = (ClampMin = "1"))
	int32 MaxCm = 30;
};
