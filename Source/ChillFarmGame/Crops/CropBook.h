#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "Companions.h"

#include "CropBook.generated.h"

class UCropType;


// The crops of the game until there are crop assets: at least two for every season, so fields can be rotated.
//
// Only the class default object exists. The crops are its subobjects, drawn with tinted engine shapes, and saves
// point at them by path like at any asset (UCraftBook does the same). A seed stall with its own list of
// seeds, or a farmer with their own starting seeds, does not use it.
UCLASS(Abstract)
class CHILLFARMGAME_API UCropBook : public UDataAsset
{
	GENERATED_BODY()

public:
	UCropBook();

	static const UCropBook& Get() { return *GetDefault<UCropBook>(); }

	// nullptr when there is none.
	const UCropType* FindCrop(FName InId) const;

public:
	// The first one is what a new farm starts with.
	UPROPERTY(VisibleAnywhere, Category = "Crop")
	TArray<TObjectPtr<UCropType>> Crops;

	// Crops that help each other grow side by side.
	TArray<FCompanionPair> Companions;
};
