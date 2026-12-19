#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"

#include "FarmerAttributeSet.generated.h"


// The farmer's numbers that effects can change.
//
// A subobject of the actor that has the ability system (the player controller): the ability system only
// finds sets whose outer is that actor. Read and changed through UFarmerComponent.
UCLASS()
class CHILLFARMGAME_API UFarmerAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UFarmerAttributeSet();

	// What is left today. Only instant effects change it.
	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FGameplayAttributeData Energy;
	ATTRIBUTE_ACCESSORS_BASIC(UFarmerAttributeSet, Energy)

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FGameplayAttributeData MaxEnergy;
	ATTRIBUTE_ACCESSORS_BASIC(UFarmerAttributeSet, MaxEnergy)

	// What an action's energy cost is multiplied by.
	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FGameplayAttributeData EnergyCostMultiplier;
	ATTRIBUTE_ACCESSORS_BASIC(UFarmerAttributeSet, EnergyCostMultiplier)

	// What the pawn's walking speed is multiplied by.
	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FGameplayAttributeData MoveSpeedMultiplier;
	ATTRIBUTE_ACCESSORS_BASIC(UFarmerAttributeSet, MoveSpeedMultiplier)

protected:
	// Both, or the base value drifts past the limits while the current value looks right.
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;

private:
	void ClampValue(const FGameplayAttribute& InAttribute, float& InOutValue) const;
};
