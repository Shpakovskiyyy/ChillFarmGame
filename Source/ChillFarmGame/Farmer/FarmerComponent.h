#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "FarmInventory.h"
#include "FarmTool.h"
#include "ShippingSubsystem.h"
#include "TileFarming.h"

#include "FarmerComponent.generated.h"

class UCropType;
class UShippingSubsystem;
struct FSavedFarmer;


// The farmer: what they carry, which tool is in their hand and how much energy is left today.
//
// Lives on the player controller, which stays for the whole game while pawns may come and go. It only
// keeps the state and its rules; the controller decides when a tool is used and does the tile work.
// Every night (going to bed or the clock running out) the shipping bin pays out and energy comes back.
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

	// The night: the shipping bin's payout goes into the wallet, energy is refilled. Bound to the day
	// cycle's OnNight at BeginPlay; tests call it directly.
	void RunNight(UShippingSubsystem* InShipping);
	const FShippingPayout& GetLastNightPayout() const { return LastNightPayout; }

	// Energy.
	float GetEnergy() const { return Energy; }
	float GetMaxEnergy() const { return MaxEnergy; }
	float GetEnergyCost(TileFarming::EFarmAction InAction) const;
	bool CanAfford(TileFarming::EFarmAction InAction) const { return Energy >= GetEnergyCost(InAction); }
	// Takes the action's cost. False, and nothing taken, when there is not enough left.
	bool SpendEnergy(TileFarming::EFarmAction InAction);
	void RefillEnergy() { Energy = MaxEnergy; }

	// Save game. Restore returns how many saved stacks were dropped because their crop is gone.
	void CaptureTo(FSavedFarmer& OutSaved) const;
	int32 RestoreFrom(const FSavedFarmer& InSaved);

	const UCropType* GetStartingSeedCrop() const;

protected:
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

private:
	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FFarmInventory Inventory;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FFarmToolSlot Selected;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	float Energy = 0.f;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	int32 Money = 0;

	FShippingPayout LastNightPayout;
};
