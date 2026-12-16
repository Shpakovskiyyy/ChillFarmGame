#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "FarmActions.h"
#include "FarmInventory.h"
#include "FarmTool.h"
#include "ShippingSubsystem.h"
#include "TileFarming.h"

#include "FarmerComponent.generated.h"

class UAbilitySystemComponent;
class UCropType;
class UFarmerAttributeSet;
class UFarmerEffect;
class UShippingSubsystem;
struct FSavedFarmer;


// The farmer: what they carry, which tool is in their hand and how much energy is left today.
//
// Lives on the player controller, which stays for the whole game while pawns may come and go. It only
// keeps the state and its rules; the controller decides when a tool is used and does the tile work.
// Every night (going to bed or the clock running out) the shipping bin pays out and energy comes back.
//
// Energy, effects and farm actions live in the owner's ability system (Docs/GASPlan.md); this is the way to
// them for everything else. Without one (a component made on its own in a test) there is no energy.
UCLASS(ClassGroup = (Farming), meta = (BlueprintSpawnableComponent))
class CHILLFARMGAME_API UFarmerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFarmerComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	// Inventory.
	const FFarmInventory& GetInventory() const { return Inventory; }
	int32 AddItem(EItemKind InKind, const UCropType* InCrop, int32 InCount);
	bool RemoveItem(EItemKind InKind, const UCropType* InCrop, int32 InCount);

	// What a new farm starts with. Done at BeginPlay; a loaded save replaces it.
	void GiveStartingKit();

	// Tools. The wheel shows the tools first, then one slot per carried seed.
	TArray<FFarmToolSlot> GetToolSlots() const;
	const FFarmToolSlot& GetSelectedSlot() const { return Selected; }
	void SelectSlot(const FFarmToolSlot& InSlot);

	// Money.
	int32 GetMoney() const { return Money; }
	void AddMoney(int32 InAmount) { Money += FMath::Max(0, InAmount); }
	// Takes the money, or nothing when there is not enough.
	bool TrySpend(int32 InAmount);

	// The night: the shipping bin's payout goes into the wallet, the day's effects end and energy is
	// refilled. A farmer who did not go to bed before the clock ran out wakes up tired. Bound to the day
	// cycle's OnNight at BeginPlay; tests call it directly.
	void RunNight(UShippingSubsystem* InShipping, bool bInClockRanOut = false);
	const FShippingPayout& GetLastNightPayout() const { return LastNightPayout; }

	// Energy.
	float GetEnergy() const;
	float GetMaxEnergy() const;
	// What the action takes now, with the effects of the moment. Always a whole number.
	float GetEnergyCost(TileFarming::EFarmAction InAction) const;
	bool CanAfford(TileFarming::EFarmAction InAction) const { return GetEnergy() >= GetEnergyCost(InAction); }
	// Adds energy, or takes it when negative. Stays between 0 and the maximum.
	void ChangeEnergy(float InAmount);
	void RefillEnergy() { ChangeEnergy(GetMaxEnergy()); }

	// Buffs and debuffs. They last clock hours and end with the night. Applying one again starts it over.
	// InHours below 0 means as long as the effect says.
	void ApplyEffect(TSubclassOf<UFarmerEffect> InEffect, float InHours = -1.f);
	// 0 when the farmer does not have it.
	float GetEffectHoursLeft(TSubclassOf<UFarmerEffect> InEffect) const;

	// Does a farm action and takes its energy. The caller checks the reach.
	FFarmActionResult DoFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot);

	// Save game. Restore returns how many saved stacks were dropped because their crop is gone.
	void CaptureTo(FSavedFarmer& OutSaved) const;
	int32 RestoreFrom(const FSavedFarmer& InSaved);

	const UCropType* GetStartingSeedCrop() const;

protected:
	// The maximum without effects.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "1"))
	float MaxEnergy = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "0"))
	float TillCost = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "0"))
	float WaterCost = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "0"))
	float PlantCost = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "0"))
	float HarvestCost = 1.f;

	// The seeds a new farm starts with. Empty: the placeholder crop (UCropType's defaults).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Start")
	TObjectPtr<UCropType> StartingSeedCrop = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Start", meta = (ClampMin = "0"))
	int32 StartingSeedCount = 15;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Start", meta = (ClampMin = "0"))
	int32 StartingMoney = 100;

private:
	void HandleNight(int32 InDay);
	// A seed slot whose seeds ran out falls back to the hand.
	void ValidateSelection();

	UAbilitySystemComponent* GetAbilitySystem() const;
	const UFarmerAttributeSet* GetAttributes() const;
	// Ends every UFarmerEffect, or only those of one class.
	void RemoveEffects(TSubclassOf<UFarmerEffect> InEffect = nullptr);

private:
	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FFarmInventory Inventory;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FFarmToolSlot Selected;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	int32 Money = 0;

	FShippingPayout LastNightPayout;
};
