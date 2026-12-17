#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"

#include "FarmerEffects.generated.h"


// Adds (or, negative, takes) the energy given as Data.Energy, at once. Every change of energy during
// play goes through it: action costs, sprinting, sleep, later food. UFarmerComponent::ChangeEnergy applies it.
UCLASS()
class CHILLFARMGAME_API UFarmerEnergyEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UFarmerEnergyEffect();
};


// Multiplies the walking speed by the factor given as Data.MoveSpeed, until it is taken away. For states
// the farmer is in rather than buffs: sprinting and the carried load. Those follow from the keys and the
// inventory, so this is not a UFarmerEffect: the night does not end it and the save does not keep it.
// UFarmerComponent applies it.
UCLASS()
class CHILLFARMGAME_API UFarmerSpeedEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UFarmerSpeedEffect();
};


// A buff or debuff that lasts some clock hours, and never past the night. Saved with the farm, as its
// class and the hours left, so everything else about it must come from the class.
// Applied with UFarmerComponent::ApplyEffect, which turns the hours into seconds.
UCLASS(Abstract)
class CHILLFARMGAME_API UFarmerEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UFarmerEffect();

	// How long it lasts, in hours on the farm's clock.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Farmer", meta = (ClampMin = "0"))
	float Hours = 1.f;

protected:
	// For the constructors of C++ effects. Multiplies the attribute; several effects multiply together.
	void AddMultiplier(const FGameplayAttribute& InAttribute, float InFactor);
	// The tag the farmer has while the effect lasts.
	void GrantTag(const FGameplayTag& InTag);
};


// The farmer stayed up until the clock ran out: until noon work takes more energy and walking is slower.
UCLASS()
class CHILLFARMGAME_API UFarmerEffect_Tired : public UFarmerEffect
{
	GENERATED_BODY()

public:
	UFarmerEffect_Tired();
};
