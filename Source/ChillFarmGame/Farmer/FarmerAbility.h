#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTargetTypes.h"

#include "FarmActions.h"

#include "FarmerAbility.generated.h"

class UFarmerComponent;


// Something the farmer does that takes energy. The cost comes from UFarmerComponent, the same number the
// wheel shows.
//
// The cost functions are overridden because the ability system's own check never sees an amount filled in by
// code: it would read the cost as 0 and allow everything.
UCLASS(Abstract)
class CHILLFARMGAME_API UFarmerAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UFarmerAbility();

	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	// What it costs now, with the multipliers of the moment.
	virtual float GetEnergyCost(const UFarmerComponent& InFarmer) const { return 0.f; }

	static UFarmerComponent* FindFarmer(const FGameplayAbilityActorInfo* InActorInfo);
};


// Where a farm action is done and with what.
USTRUCT()
struct FFarmActionTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	FIntPoint Tile = FIntPoint::ZeroValue;
	FFarmToolSlot Slot;
	// Which way an upgraded tool works; none for only the tile.
	FIntPoint Facing = FIntPoint::ZeroValue;

	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
};


// One farm action on a tile (several with an upgraded tool): does the work, and only if that worked takes
// the energy, the tool's wear and the can's water, gives experience and plays the farmer's animation. Over at once; the animation plays on by itself.
//
// Each action is its own small class because the cost is checked before an ability hears what it was
// started for.
UCLASS(Abstract)
class CHILLFARMGAME_API UFarmActionAbility : public UFarmerAbility
{
	GENERATED_BODY()

public:
	// Gives the ability system every farm action.
	static void GiveAll(UAbilitySystemComponent& InAbilitySystem);

	// Does an action through its ability. Not done when the farmer is too tired, the hoe is broken or the can
	// is empty (UFarmerComponent::GetActionBlock), something blocks the action, there is no body, or the tile does not allow it.
	static FFarmActionResult Run(UAbilitySystemComponent& InAbilitySystem, TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot,
		const FIntPoint& InFacing = FIntPoint::ZeroValue);

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// The tool is part of the cost: its wear, and the water in the can. The cost is checked once more after
	// the work, so the work itself must not spend any of it.
	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	virtual float GetEnergyCost(const UFarmerComponent& InFarmer) const override;

	// For the constructors of the actions.
	void SetAction(TileFarming::EFarmAction InAction, const FGameplayTag& InTag);

private:
	int32 GetXp(const FFarmActionResult& InResult) const;

private:
	TileFarming::EFarmAction Action = TileFarming::EFarmAction::None;
	FFarmActionResult LastResult;
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Till : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Till();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Water : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Water();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Plant : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Plant();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Harvest : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Harvest();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Refill : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Refill();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_ClearWeeds : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_ClearWeeds();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Chop : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Chop();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Fertilize : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Fertilize();
};

UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_DigUp : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_DigUp();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Pick : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Pick();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_ClearPests : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_ClearPests();
};


UCLASS()
class CHILLFARMGAME_API UFarmActionAbility_Mine : public UFarmActionAbility
{
	GENERATED_BODY()

public:
	UFarmActionAbility_Mine();
};
