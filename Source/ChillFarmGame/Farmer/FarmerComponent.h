#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "FarmAccounts.h"
#include "FarmActions.h"
#include "FarmCalendar.h"
#include "FarmInventory.h"
#include "FarmTool.h"
#include "FishLog.h"
#include "NightReport.h"
#include "TileFarming.h"
#include "ToolWear.h"

#include "ActiveGameplayEffectHandle.h"

#include "FarmerComponent.generated.h"

class UAbilitySystemComponent;
class UCropType;
class UFarmerAttributeSet;
class UFarmerEffect;
class UFishType;
class UShippingSubsystem;
struct FSavedFarmer;


// The farmer: what they carry, which tool is in their hand and what state it is in, their experience and how
// much energy is left today.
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
	int32 AddItem(const FItemKey& InItem, int32 InCount);
	int32 AddItem(EItemKind InKind, const UCropType* InCrop, int32 InCount) { return AddItem(FItemKey::OfCrop(InKind, InCrop), InCount); }
	bool RemoveItem(const FItemKey& InItem, int32 InCount);
	// Of any quality, the worst first.
	bool RemoveItem(EItemKind InKind, const UCropType* InCrop, int32 InCount);

	// What a new farm starts with. Done at BeginPlay; a loaded save replaces it.
	void GiveStartingKit();

	// Tools. The wheel shows the tools first, then one slot per carried seed and per thing to place.
	TArray<FFarmToolSlot> GetToolSlots() const;
	const FFarmToolSlot& GetSelectedSlot() const { return Selected; }
	void SelectSlot(const FFarmToolSlot& InSlot);

	// The state of the tools. The hoe, the watering can, the pickaxe and the axe have a level; only the hoe wears
	// out, the can's limit is its water.
	int32 GetToolLevel(EFarmTool InTool) const;
	int32 GetUpgradeCost(EFarmTool InTool) const;
	// Pays and goes up a level, or does nothing: not enough money, the best level already, or no such tool.
	bool UpgradeTool(EFarmTool InTool);
	const FToolWear& GetHoeWear() const { return HoeWear; }
	// Pays for and mends the whole hoe, or does nothing.
	bool RepairHoe();
	int32 GetCanWater() const { return CanWater; }
	int32 GetCanCapacity() const;
	// Fills the can and returns the units added.
	int32 RefillCan();
	// Pours this much into the can, as far as it fits. Returns the units added.
	int32 AddCanWater(int32 InAmount);
	// The number the HUD shows with a tool: the hoe's wear or the can's water. False for other tools.
	bool GetToolMeter(EFarmTool InTool, int32& OutNow, int32& OutMax) const;

	// Whether the farmer can do an action now and, if not, why. The ability, the wheel and the messages all
	// ask this.
	EFarmActionBlock GetActionBlock(TileFarming::EFarmAction InAction) const;
	// What an action that was done on this many tiles takes from its tool. The ability's cost calls it.
	void UseTool(TileFarming::EFarmAction InAction, int32 InTiles);

	// Hits on the tree or rock being worked. Turning to another one starts over; nothing is saved. Returns the
	// hits so far, this one included.
	int32 AddGatherHit(const FIntPoint& InTile);
	void ResetGatherHits() { GatherHits = 0; }

	// Experience. Only grows; the level follows from it (Experience::LevelFor).
	int32 GetXp() const { return Xp; }
	int32 GetLevel() const;
	// Returns whether it brought the next level.
	bool AddXp(int32 InXp);

	// Fishing. A catch goes into the inventory and the log; returns whether it is the biggest of its kind.
	bool AddCatch(const UFishType& InFish, int32 InCm);
	const FFishLog& GetFishLog() const { return FishLog; }

	// Money.
	const FFarmAccounts& GetAccounts() const { return Accounts; }
	int32 GetMoney() const { return Accounts.Wallet.Gold; }
	void AddMoney(int32 InAmount) { Accounts.Wallet.Earn(InAmount); }
	// Takes the money, or nothing when there is not enough. Something free is always affordable.
	bool TrySpend(int32 InAmount);
	// The bank. Each does all of it or nothing; Repay pays what it can and returns that (FFarmAccounts).
	bool Deposit(int32 InAmount) { return Accounts.Deposit(InAmount); }
	bool Withdraw(int32 InAmount) { return Accounts.Withdraw(InAmount); }
	bool Borrow(int32 InAmount) { return Accounts.Borrow(InAmount); }
	int32 Repay(int32 InAmount) { return Accounts.Repay(InAmount); }

	// The night of InDay, the day that is ending. The money first: the shipping bin's payout goes into the wallet
	// and the earnings ledger, savings earn interest and a season's last night takes its tax. Then the farmer: the
	// day's effects end, the can is filled and they wake with the energy their bedtime gives
	// (Stamina::GetMorningStamina). The bedtime is a clock hour; at DayEndHour the clock ran out on them and they
	// wake up tired. Bound to the day cycle's OnNight at BeginPlay; tests call it directly.
	void RunNight(int32 InDay, UShippingSubsystem* InShipping, float InBedHour = 22.f);
	// A nap of this many minutes, once the clock has moved on by them (UDayCycleSubsystem::PassHours): it gives energy
	// (Nap::Restore) and the effects run that much shorter.
	void TakeNap(int32 InMinutes);
	const FNightReport& GetLastNight() const { return LastNight; }
	const FShippingPayout& GetLastNightPayout() const { return LastNight.Payout; }

	// Energy.
	float GetEnergy() const;
	float GetMaxEnergy() const;
	// What the action takes now, with the effects of the moment. Always a whole number, but sprinting takes
	// fractions.
	float GetEnergyCost(TileFarming::EFarmAction InAction) const;
	bool CanAfford(TileFarming::EFarmAction InAction) const { return GetEnergy() >= GetEnergyCost(InAction); }
	// Adds energy, or takes it when negative. Stays between 0 and the maximum.
	void ChangeEnergy(float InAmount);
	void RefillEnergy() { ChangeEnergy(GetMaxEnergy()); }

	// Walking speed. Called every frame with whether the farmer wants to sprint and is on the move: takes the
	// energy for it and sets the speed (Sprint::Step).
	void UpdateSprint(bool bInWantsSprint, float InDeltaSeconds);
	bool IsSprinting() const { return SprintSpeed.Factor > 1.f; }
	// Walking on a worn path is faster (PathSpeed).
	void SetOnPath(bool bInOnPath);
	// Snow on the ground (0..1) slows the farmer down, except on a road (SnowWalking).
	void SetInSnow(float InCover, bool bInOnRoad);
	// What one of an item weighs in the backpack, in kilograms.
	float GetItemWeight(const FItemKey& InItem) const;

	// What the inventory weighs. Past half of CarryCapacity it slows the farmer down (CarryLoad::SpeedFor).
	float GetCarriedLoad() const;
	// CarryCapacity, more with a bigger backpack (BackpackUpgrade).
	float GetCarryCapacity() const;
	int32 GetBackpackLevel() const { return BackpackLevel; }
	// 0 for the biggest one.
	int32 GetBackpackCost() const;
	// Pays for the next backpack, or does nothing.
	bool UpgradeBackpack();

	// Buffs and debuffs. They last clock hours and end with the night. Applying one again starts it over.
	// InHours below 0 means as long as the effect says.
	void ApplyEffect(TSubclassOf<UFarmerEffect> InEffect, float InHours = -1.f);
	// 0 when the farmer does not have it.
	float GetEffectHoursLeft(TSubclassOf<UFarmerEffect> InEffect) const;

	// Does a farm action and takes its energy, wear and water. The caller checks the reach. InFacing is which
	// way an upgraded tool works (FarmActions::GetFacing); without one it works only this tile.
	FFarmActionResult DoFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot,
		const FIntPoint& InFacing = FIntPoint::ZeroValue);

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

	// One hit with the axe or the pickaxe.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "0"))
	float GatherCost = 2.f;

	// One cast of the rod, however long the wait.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Energy", meta = (ClampMin = "0"))
	float FishCost = 5.f;

	// The load the farmer carries at 0.7 of their speed; more than that halves it. Produce weighs 1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Load", meta = (ClampMin = "1"))
	float CarryCapacity = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Load", meta = (ClampMin = "0"))
	float SeedWeight = 0.1f;

	// The seeds a new farm starts with. Empty: the placeholder crop (UCropType's defaults).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Start")
	TObjectPtr<UCropType> StartingSeedCrop = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Start", meta = (ClampMin = "0"))
	int32 StartingSeedCount = 15;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer|Start", meta = (ClampMin = "0"))
	int32 StartingMoney = 100;

private:
	// Something that changes the walking speed for as long as it lasts, and its effect.
	struct FSpeedSource
	{
		FActiveGameplayEffectHandle Handle;
		float Factor = 1.f;
	};
	void SetSpeed(FSpeedSource& InOutSource, float InFactor);
	void UpdateLoad();

	void HandleNight(int32 InDay);
	// The night's money, in its fixed order.
	void RunAccountsNight(int32 InDay, UShippingSubsystem* InShipping);
	// A slot of seeds or things to place that ran out falls back to the hand.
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
	int32 Xp = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer")
	FFishLog FishLog;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer|Tools")
	int32 HoeLevel = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer|Tools")
	int32 CanLevel = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer|Tools")
	int32 PickaxeLevel = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer|Tools")
	int32 AxeLevel = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Farmer|Tools")
	int32 BackpackLevel = 0;

	// Full from the start: the constructor fills it.
	UPROPERTY(VisibleInstanceOnly, Category = "Farmer|Tools")
	int32 CanWater = 0;

	FToolWear HoeWear = FToolWear(100);

	// Everything that is money.
	FFarmAccounts Accounts;

	FSpeedSource SprintSpeed;
	FSpeedSource LoadSpeed;
	FSpeedSource PathSpeedSource;
	FSpeedSource SnowSpeed;

	FIntPoint GatherTile = FIntPoint::ZeroValue;
	int32 GatherHits = 0;

	FNightReport LastNight;
};
