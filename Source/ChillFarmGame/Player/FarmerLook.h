#pragma once

#include "CoreMinimal.h"

#include "FarmerLook.generated.h"


// How a farmer looks: one part id per slot, so parts can be mixed and a save keeps meaning when farmers are
// added (D88). An id is the name of the farmer the part was made for.
USTRUCT(BlueprintType)
struct FFarmerLook
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FName Head;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FName Torso;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FName Legs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FName Feet;

	// FarmerLooks::BareHead for none.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FName Hat;

	// Things worn besides, such as glasses.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	TArray<FName> Extras;

	bool operator==(const FFarmerLook& Other) const
	{
		return Head == Other.Head && Torso == Other.Torso && Legs == Other.Legs && Feet == Other.Feet && Hat == Other.Hat
			&& Extras == Other.Extras;
	}
};


// The farmers there are and where their parts live. Pure. The folders are always cooked (DefaultGame.ini).
namespace FarmerLooks
{
	inline const FName YoungFarmer(TEXT("YoungFarmer"));
	inline const FName GirlFarmer(TEXT("GirlFarmer"));
	inline const FName BeardedFarmer(TEXT("BeardedFarmer"));
	inline const FName BareHead(TEXT("Bare"));
	inline const FName BeekeeperGlasses(TEXT("BeekeeperGlasses"));

	// The farmers a player can be, the default one first. The other farmer models are for villagers.
	CHILLFARMGAME_API TConstArrayView<FName> Selectable();

	// Everything of one farmer, hat on. Any farmer with a model, selectable or not; an unknown id gives the
	// Young farmer.
	CHILLFARMGAME_API FFarmerLook Of(FName InFarmer);

	// A look the player may wear: every missing or unknown part, and every part of a farmer who cannot be
	// selected, becomes the Young farmer's. Unknown extras are dropped.
	CHILLFARMGAME_API FFarmerLook Resolve(const FFarmerLook& InLook);

	// Slot is Head, Torso, Legs or Feet.
	CHILLFARMGAME_API FString PartPath(FName InFarmer, const TCHAR* InSlot);
	// Empty when there is no such hat.
	CHILLFARMGAME_API FString HatPath(FName InHat);
	// Empty when there is no such extra.
	CHILLFARMGAME_API FString ExtraPath(FName InExtra);
}
