#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "ItemType.generated.h"

class UTexture2D;


// A kind of item that does not come from a crop: wood, stone, honey, an egg, a fence.
//
// Read-only data, like UCropType. Stacks and saves point at it; recipes tell items apart by their id.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UItemType : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Id when set, otherwise the asset's name.
	FName GetItemId() const { return Id.IsNone() ? GetFName() : Id; }

public:
	// Names the item in recipes. Leave empty to use the asset's name. Two items never share one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TSoftObjectPtr<UTexture2D> Icon;

	// Money one brings when shipped. An item without a price cannot be shipped.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "0"))
	int32 SellPrice = 0;

	// What one weighs in the backpack. A harvested crop weighs 1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "0"))
	float Weight = 1.f;

	// Whether "Ship all" takes it too. Off for things the player gathers to build with.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	bool bShipWithAll = false;
};
