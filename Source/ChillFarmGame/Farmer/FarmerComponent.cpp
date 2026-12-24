#include "FarmerComponent.h"

#include "BackpackUpgrade.h"
#include "CarryLoad.h"
#include "CropBook.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "Experience.h"
#include "FarmerAbility.h"
#include "FarmerAttributeSet.h"
#include "FarmerEffects.h"
#include "FarmerRules.h"
#include "FarmerTags.h"
#include "FarmSaveGame.h"
#include "FishingAbility.h"
#include "FishType.h"
#include "ItemType.h"
#include "Nap.h"
#include "PathSpeed.h"
#include "SnowWalking.h"
#include "PlaceableType.h"
#include "SeasonEnd.h"
#include "ShippingSubsystem.h"
#include "Sprint.h"
#include "Stamina.h"
#include "ToolUpgrade.h"
#include "WateringCan.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarmer, Log, All);


namespace FarmerComponentPrivate
{
	// Tools have levels 0 to 3 and cans tiers 1 to 3: the last level waters more tiles but holds no more.
	int32 GetCanTier(int32 InLevel)
	{
		return FMath::Clamp(InLevel + 1, 1, 3);
	}

	// The farmer effects that are active now, of one class or (nullptr) all of them.
	TArray<FActiveGameplayEffectHandle> FindEffects(const UAbilitySystemComponent& InAbilitySystem, TSubclassOf<UFarmerEffect> InEffect)
	{
		const UClass* Class = InEffect ? InEffect.Get() : UFarmerEffect::StaticClass();

		FGameplayEffectQuery Query;
		Query.CustomMatchDelegate.BindLambda([Class](const FActiveGameplayEffect& InActive)
		{
			return InActive.Spec.Def && InActive.Spec.Def->IsA(Class);
		});
		return InAbilitySystem.GetActiveEffects(Query);
	}
}


UFarmerComponent::UFarmerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Accounts.Wallet.Gold = StartingMoney;
	RefillCan();
}

void UFarmerComponent::BeginPlay()
{
	Super::BeginPlay();

	if (auto* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->SetNumericAttributeBase(UFarmerAttributeSet::GetMaxEnergyAttribute(), MaxEnergy);
		UFarmActionAbility::GiveAll(*AbilitySystem);
		if (!AbilitySystem->FindAbilitySpecFromClass(UFishingAbility::StaticClass())) AbilitySystem->GiveAbility(FGameplayAbilitySpec(UFishingAbility::StaticClass()));
	}
	RefillEnergy();
	if (Inventory.IsEmpty()) GiveStartingKit();
	// A save may have been loaded before there was an ability system to slow.
	UpdateLoad();

	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnNight.AddUObject(this, &UFarmerComponent::HandleNight);
	}
}

void UFarmerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnNight.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

int32 UFarmerComponent::AddItem(const FItemKey& InItem, int32 InCount)
{
	const int32 Count = Inventory.Add(InItem, InCount);
	UpdateLoad();
	return Count;
}

bool UFarmerComponent::RemoveItem(const FItemKey& InItem, int32 InCount)
{
	const auto bRemoved = Inventory.Remove(InItem, InCount);
	if (!bRemoved) return false;

	ValidateSelection();
	UpdateLoad();
	return true;
}

bool UFarmerComponent::RemoveItem(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	if (!Inventory.Remove(InKind, InCrop, InCount)) return false;

	ValidateSelection();
	UpdateLoad();
	return true;
}

void UFarmerComponent::GiveStartingKit()
{
	Inventory.Add(EItemKind::Seed, GetStartingSeedCrop(), StartingSeedCount);
	Accounts.Wallet.Gold = StartingMoney;
	UpdateLoad();
}

bool UFarmerComponent::TrySpend(int32 InAmount)
{
	return InAmount == 0 || Accounts.Wallet.Spend(InAmount);
}

void UFarmerComponent::RunAccountsNight(int32 InDay, UShippingSubsystem* InShipping)
{
	LastNight = FNightReport();
	if (InShipping)
	{
		LastNight.Payout = InShipping->SellAll();
		// After the sale, so the prices shown in the day are the ones paid in its night.
		InShipping->RecoverMarket();
	}

	const auto Night = Accounts.RunNight(InDay, LastNight.Payout.Total);
	LastNight.Interest = Night.Interest;
	LastNight.NewMilestones = Night.NewMilestones;
	LastNight.TotalEarned = Accounts.Ledger.TotalBetween(1, InDay);

	// After the payout, so the last day's sale counts too.
	if (SeasonEnd::DaysLeft(InDay) > 0) return;
	LastNight.TaxDue = Accounts.GetTaxSoFar(InDay);
	LastNight.TaxPaid = Accounts.PayTax(InDay);
}

void UFarmerComponent::RunNight(int32 InDay, UShippingSubsystem* InShipping, float InBedHour)
{
	RunAccountsNight(InDay, InShipping);

	// The clock jumps over the night and the effects' timers do not, so they are ended here.
	RemoveEffects();
	const auto Rest = static_cast<float>(Stamina::GetMorningStamina(InBedHour)) / Stamina::Max;
	ChangeEnergy(GetMaxEnergy() * Rest - GetEnergy());
	if (InBedHour >= FarmCalendar::DayEndHour) ApplyEffect(UFarmerEffect_Tired::StaticClass());

	// So a farm far from any water can still be watered.
	RefillCan();
}

void UFarmerComponent::TakeNap(int32 InMinutes)
{
	auto* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem) return;

	// Like the night: the clock has jumped and the timers have not. A shorter effect is applied anew.
	TArray<TPair<TSubclassOf<UFarmerEffect>, float>> Effects;
	for (const auto& Handle : FarmerComponentPrivate::FindEffects(*AbilitySystem, nullptr))
	{
		const TSubclassOf<UFarmerEffect> Effect = AbilitySystem->GetActiveGameplayEffect(Handle)->Spec.Def->GetClass();
		Effects.Emplace(Effect, GetEffectHoursLeft(Effect) - InMinutes / 60.f);
	}
	for (const auto& Pair : Effects)
	{
		RemoveEffects(Pair.Key);
		if (Pair.Value > 0.f) ApplyEffect(Pair.Key, Pair.Value);
	}

	// The rule counts in full days' stamina, the farmer in shares of their own maximum.
	ChangeEnergy(GetMaxEnergy() * Nap::Restore(0, InMinutes) / Stamina::Max);
}

const UCropType* UFarmerComponent::GetStartingSeedCrop() const
{
	// The first crop of the book grows in spring, when a new farm starts.
	return StartingSeedCrop ? StartingSeedCrop.Get() : UCropBook::Get().Crops[0].Get();
}

TArray<FFarmToolSlot> UFarmerComponent::GetToolSlots() const
{
	TArray<FFarmToolSlot> Slots;
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Hand));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Hoe));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::WateringCan));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Axe));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Pickaxe));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Rod));
	for (const auto* Crop : Inventory.GetSeedCrops()) Slots.Add(FFarmToolSlot::MakeSeeds(Crop));
	for (const auto* Item : Inventory.GetGoods())
	{
		if (const auto* Placeable = Cast<UPlaceableType>(Item)) Slots.Add(FFarmToolSlot::MakePlaceable(Placeable));
	}
	return Slots;
}

void UFarmerComponent::SelectSlot(const FFarmToolSlot& InSlot)
{
	Selected = InSlot;
	ValidateSelection();
}

void UFarmerComponent::ValidateSelection()
{
	const auto bRanOut = (Selected.Tool == EFarmTool::Seeds && !Inventory.Has(EItemKind::Seed, Selected.Seed))
		|| (Selected.Tool == EFarmTool::Placeable && !Inventory.Has(FItemKey::OfGoods(Selected.Item)));
	if (bRanOut) Selected = FFarmToolSlot::MakeTool(EFarmTool::Hand);
}

int32 UFarmerComponent::GetToolLevel(EFarmTool InTool) const
{
	switch (InTool)
	{
		case EFarmTool::Hoe:         return HoeLevel;
		case EFarmTool::WateringCan: return CanLevel;
		case EFarmTool::Pickaxe:     return PickaxeLevel;
		case EFarmTool::Axe:         return AxeLevel;
		default:                     return 0;
	}
}

int32 UFarmerComponent::GetUpgradeCost(EFarmTool InTool) const
{
	const auto bUpgradable = InTool == EFarmTool::Hoe || InTool == EFarmTool::WateringCan || InTool == EFarmTool::Pickaxe || InTool == EFarmTool::Axe;
	return bUpgradable ? ToolUpgrade::GetNextCost(GetToolLevel(InTool)) : 0;
}

bool UFarmerComponent::UpgradeTool(EFarmTool InTool)
{
	const int32 Cost = GetUpgradeCost(InTool);
	if (Cost <= 0 || !TrySpend(Cost)) return false;

	switch (InTool)
	{
		case EFarmTool::Hoe:         ++HoeLevel; break;
		case EFarmTool::WateringCan: ++CanLevel; break;
		case EFarmTool::Pickaxe:     ++PickaxeLevel; break;
		case EFarmTool::Axe:         ++AxeLevel; break;
		default:                     checkNoEntry();
	}
	return true;
}

float UFarmerComponent::GetCarryCapacity() const
{
	return CarryCapacity * BackpackUpgrade::Slots(BackpackLevel) / BackpackUpgrade::BaseSlots;
}

int32 UFarmerComponent::GetBackpackCost() const
{
	return BackpackUpgrade::Cost(BackpackLevel);
}

bool UFarmerComponent::UpgradeBackpack()
{
	const int32 Cost = GetBackpackCost();
	if (Cost <= 0 || !TrySpend(Cost)) return false;

	++BackpackLevel;
	UpdateLoad();
	return true;
}

bool UFarmerComponent::RepairHoe()
{
	const int32 Cost = HoeWear.RepairCost();
	if (Cost <= 0 || !TrySpend(Cost)) return false;
	HoeWear.Repair();
	return true;
}

int32 UFarmerComponent::GetCanCapacity() const
{
	return WateringCan::Capacity(FarmerComponentPrivate::GetCanTier(CanLevel));
}

int32 UFarmerComponent::RefillCan()
{
	return WateringCan::Refill(CanWater, FarmerComponentPrivate::GetCanTier(CanLevel));
}

int32 UFarmerComponent::AddCanWater(int32 InAmount)
{
	const int32 Added = FMath::Clamp(InAmount, 0, FMath::Max(0, GetCanCapacity() - CanWater));
	CanWater += Added;
	return Added;
}

int32 UFarmerComponent::AddGatherHit(const FIntPoint& InTile)
{
	if (InTile != GatherTile) GatherHits = 0;
	GatherTile = InTile;
	return ++GatherHits;
}

bool UFarmerComponent::GetToolMeter(EFarmTool InTool, int32& OutNow, int32& OutMax) const
{
	switch (InTool)
	{
		case EFarmTool::Hoe:
			OutNow = HoeWear.Durability;
			OutMax = HoeWear.Max;
			return true;
		case EFarmTool::WateringCan:
			OutNow = CanWater;
			OutMax = GetCanCapacity();
			return true;
		default:
			return false;
	}
}

EFarmActionBlock UFarmerComponent::GetActionBlock(TileFarming::EFarmAction InAction) const
{
	const auto bHoe = InAction == TileFarming::EFarmAction::Till || InAction == TileFarming::EFarmAction::DigUp;
	if (bHoe && HoeWear.IsBroken()) return EFarmActionBlock::ToolBroken;
	if (InAction == TileFarming::EFarmAction::Water && CanWater <= 0) return EFarmActionBlock::CanEmpty;
	return CanAfford(InAction) ? EFarmActionBlock::None : EFarmActionBlock::TooTired;
}

void UFarmerComponent::UseTool(TileFarming::EFarmAction InAction, int32 InTiles)
{
	if (InAction == TileFarming::EFarmAction::Till || InAction == TileFarming::EFarmAction::DigUp) HoeWear.Use();
	if (InAction == TileFarming::EFarmAction::Water) WateringCan::Pour(CanWater, InTiles);
}

int32 UFarmerComponent::GetLevel() const
{
	return Experience::LevelFor(Xp);
}

bool UFarmerComponent::AddXp(int32 InXp)
{
	const int32 Before = GetLevel();
	Xp += FMath::Max(0, InXp);
	return GetLevel() > Before;
}

bool UFarmerComponent::AddCatch(const UFishType& InFish, int32 InCm)
{
	AddItem(FItemKey::OfGoods(&InFish), 1);
	return FishLog.Add(FSoftObjectPath(&InFish), InCm);
}

UAbilitySystemComponent* UFarmerComponent::GetAbilitySystem() const
{
	return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
}

const UFarmerAttributeSet* UFarmerComponent::GetAttributes() const
{
	const auto* AbilitySystem = GetAbilitySystem();
	return AbilitySystem ? AbilitySystem->GetSet<UFarmerAttributeSet>() : nullptr;
}

float UFarmerComponent::GetEnergy() const
{
	const auto* Attributes = GetAttributes();
	return Attributes ? Attributes->GetEnergy() : 0.f;
}

float UFarmerComponent::GetMaxEnergy() const
{
	const auto* Attributes = GetAttributes();
	return Attributes ? Attributes->GetMaxEnergy() : MaxEnergy;
}

float UFarmerComponent::GetEnergyCost(TileFarming::EFarmAction InAction) const
{
	auto Base = 0.f;
	switch (InAction)
	{
		case TileFarming::EFarmAction::Till:
		case TileFarming::EFarmAction::DigUp:   Base = TillCost;    break;
		case TileFarming::EFarmAction::Water:   Base = WaterCost;   break;
		case TileFarming::EFarmAction::Plant:
		case TileFarming::EFarmAction::Fertilize: Base = PlantCost; break;
		case TileFarming::EFarmAction::Pick:
		case TileFarming::EFarmAction::ClearPests:
		case TileFarming::EFarmAction::Harvest:
		case TileFarming::EFarmAction::ClearWeeds: Base = HarvestCost; break;
		case TileFarming::EFarmAction::Chop:
		case TileFarming::EFarmAction::Mine:    Base = GatherCost;  break;
		case TileFarming::EFarmAction::Fish:    Base = FishCost;    break;
		default:                                break;
	}

	const auto* Attributes = GetAttributes();
	return FarmerRules::GetEnergyCost(Base, Attributes ? Attributes->GetEnergyCostMultiplier() : 1.f);
}

void UFarmerComponent::ChangeEnergy(float InAmount)
{
	auto* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem) return;

	const auto Spec = AbilitySystem->MakeOutgoingSpec(UFarmerEnergyEffect::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(FarmerTags::Data_Energy, InAmount);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

void UFarmerComponent::UpdateSprint(bool bInWantsSprint, float InDeltaSeconds)
{
	const auto Energy = GetEnergy();
	const auto Step = Sprint::Step(Energy, bInWantsSprint, InDeltaSeconds);
	if (Step.Stamina < Energy) ChangeEnergy(Step.Stamina - Energy);
	SetSpeed(SprintSpeed, Step.SpeedMultiplier);
}

void UFarmerComponent::SetOnPath(bool bInOnPath)
{
	SetSpeed(PathSpeedSource, PathSpeed::Multiplier(bInOnPath, false));
}

void UFarmerComponent::SetInSnow(float InCover, bool bInOnRoad)
{
	// The cover creeps every frame while it snows or melts. Whole percents keep the effect from being
	// applied anew each time.
	SetSpeed(SnowSpeed, FMath::RoundToFloat(SnowWalking::GetSpeedMultiplier(InCover, bInOnRoad) * 100.f) / 100.f);
}

float UFarmerComponent::GetCarriedLoad() const
{
	auto Load = 0.f;
	for (const auto& Stack : Inventory.GetStacks()) Load += Stack.Count * GetItemWeight(Stack.GetKey());
	return Load;
}

float UFarmerComponent::GetItemWeight(const FItemKey& InItem) const
{
	if (InItem.Kind == EItemKind::Seed) return SeedWeight;
	return InItem.Item ? InItem.Item->Weight : 1.f;
}

void UFarmerComponent::UpdateLoad()
{
	SetSpeed(LoadSpeed, CarryLoad::SpeedFor(GetCarriedLoad(), GetCarryCapacity()));
}

void UFarmerComponent::SetSpeed(FSpeedSource& InOutSource, float InFactor)
{
	auto* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem || InOutSource.Factor == InFactor) return;

	if (InOutSource.Handle.IsValid()) AbilitySystem->RemoveActiveGameplayEffect(InOutSource.Handle);
	InOutSource.Handle.Invalidate();
	InOutSource.Factor = InFactor;
	if (InFactor == 1.f) return;

	const auto Spec = AbilitySystem->MakeOutgoingSpec(UFarmerSpeedEffect::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(FarmerTags::Data_MoveSpeed, InFactor);
	InOutSource.Handle = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

void UFarmerComponent::ApplyEffect(TSubclassOf<UFarmerEffect> InEffect, float InHours)
{
	auto* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem || !InEffect) return;

	const auto Hours = InHours < 0.f ? InEffect.GetDefaultObject()->Hours : InHours;
	const auto Seconds = FarmerRules::HoursToSeconds(Hours, UDayCycleSubsystem::GetDayLengthSeconds());
	if (Seconds <= 0.f) return;

	RemoveEffects(InEffect);

	const auto Spec = AbilitySystem->MakeOutgoingSpec(InEffect, 1.f, AbilitySystem->MakeEffectContext());
	// Locked, or applying it works the length out again from the class.
	Spec.Data->SetDuration(Seconds, true);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

float UFarmerComponent::GetEffectHoursLeft(TSubclassOf<UFarmerEffect> InEffect) const
{
	const auto* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem || !InEffect) return 0.f;

	const auto Handles = FarmerComponentPrivate::FindEffects(*AbilitySystem, InEffect);
	const auto* Active = Handles.IsEmpty() ? nullptr : AbilitySystem->GetActiveGameplayEffect(Handles[0]);
	if (!Active) return 0.f;
	return FarmerRules::SecondsToHours(Active->GetTimeRemaining(GetWorld()->GetTimeSeconds()), UDayCycleSubsystem::GetDayLengthSeconds());
}

void UFarmerComponent::RemoveEffects(TSubclassOf<UFarmerEffect> InEffect)
{
	auto* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem) return;

	for (const auto& Handle : FarmerComponentPrivate::FindEffects(*AbilitySystem, InEffect)) AbilitySystem->RemoveActiveGameplayEffect(Handle);
}

FFarmActionResult UFarmerComponent::DoFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot,
	const FIntPoint& InFacing)
{
	auto* AbilitySystem = GetAbilitySystem();
	return AbilitySystem ? UFarmActionAbility::Run(*AbilitySystem, InAction, InTile, InSlot, InFacing) : FFarmActionResult();
}

void UFarmerComponent::CaptureTo(FSavedFarmer& OutSaved) const
{
	FarmSave::SaveItems(Inventory, OutSaved.Items);
	OutSaved.Energy = GetEnergy();
	OutSaved.Effects.Reset();
	if (const auto* AbilitySystem = GetAbilitySystem())
	{
		const auto Now = GetWorld()->GetTimeSeconds();
		for (const auto& Handle : FarmerComponentPrivate::FindEffects(*AbilitySystem, nullptr))
		{
			const auto* Active = AbilitySystem->GetActiveGameplayEffect(Handle);
			auto& Effect = OutSaved.Effects.AddDefaulted_GetRef();
			Effect.Effect = FSoftClassPath(Active->Spec.Def->GetClass());
			Effect.HoursLeft = FarmerRules::SecondsToHours(Active->GetTimeRemaining(Now), UDayCycleSubsystem::GetDayLengthSeconds());
		}
	}
	OutSaved.Money = GetMoney();
	OutSaved.Savings = Accounts.Savings;
	OutSaved.Debt = Accounts.Debt;
	OutSaved.Earnings.Reset();
	for (const auto& Pair : Accounts.Ledger.Totals) OutSaved.Earnings.Add({ Pair.Key, Pair.Value });
	// The same ledger always gives the same save.
	OutSaved.Earnings.Sort([](const FSavedEarning& A, const FSavedEarning& B) { return A.Day < B.Day; });
	OutSaved.Xp = Xp;
	OutSaved.FishLog = FishLog;
	OutSaved.HoeLevel = HoeLevel;
	OutSaved.HoeDurability = HoeWear.Durability;
	OutSaved.CanLevel = CanLevel;
	OutSaved.PickaxeLevel = PickaxeLevel;
	OutSaved.AxeLevel = AxeLevel;
	OutSaved.BackpackLevel = BackpackLevel;
	OutSaved.CanWater = CanWater;
	OutSaved.SelectedTool = Selected.Tool;
	OutSaved.SelectedSeed = Selected.Seed ? FSoftObjectPath(Selected.Seed.Get()) : FSoftObjectPath();
	OutSaved.SelectedItem = Selected.Item ? FSoftObjectPath(Selected.Item.Get()) : FSoftObjectPath();
}

int32 UFarmerComponent::RestoreFrom(const FSavedFarmer& InSaved)
{
	const int32 Dropped = FarmSave::LoadItems(InSaved.Items, Inventory);

	// Effects first: one that raises the maximum must be there before the energy is cut to it.
	RemoveEffects();
	for (const auto& Saved : InSaved.Effects)
	{
		const TSubclassOf<UFarmerEffect> Effect = Saved.Effect.TryLoadClass<UFarmerEffect>();
		if (Effect)
		{
			ApplyEffect(Effect, Saved.HoursLeft);
		}
		else
		{
			UE_LOG(LogFarmer, Warning, TEXT("Dropped the saved effect '%s': it no longer exists"), *Saved.Effect.ToString());
		}
	}
	if (auto* AbilitySystem = GetAbilitySystem()) AbilitySystem->SetNumericAttributeBase(UFarmerAttributeSet::GetEnergyAttribute(), InSaved.Energy);
	// Saves from before money existed keep the starting money.
	if (InSaved.Money >= 0) Accounts.Wallet.Gold = FMath::Min(InSaved.Money, FWallet::GoldCap);
	// Always replaced, also by nothing: an older save loaded mid-play must not keep today's.
	Accounts.Savings = FMath::Clamp(InSaved.Savings, 0, FWallet::GoldCap);
	Accounts.Debt = FMath::Max(0, InSaved.Debt);
	Accounts.Ledger = FEarningsLedger();
	for (const auto& Earning : InSaved.Earnings) Accounts.Ledger.Add(Earning.Day, Earning.Amount);

	// Saves from before tools had a state get a whole hoe and a full can.
	Xp = FMath::Max(0, InSaved.Xp);
	FishLog = InSaved.FishLog;
	HoeLevel = FMath::Clamp(InSaved.HoeLevel, 0, ToolUpgrade::MaxLevel);
	CanLevel = FMath::Clamp(InSaved.CanLevel, 0, ToolUpgrade::MaxLevel);
	PickaxeLevel = FMath::Clamp(InSaved.PickaxeLevel, 0, ToolUpgrade::MaxLevel);
	AxeLevel = FMath::Clamp(InSaved.AxeLevel, 0, ToolUpgrade::MaxLevel);
	BackpackLevel = FMath::Clamp(InSaved.BackpackLevel, 0, BackpackUpgrade::MaxLevel);
	HoeWear.Durability = InSaved.HoeDurability < 0 ? HoeWear.Max : FMath::Min(InSaved.HoeDurability, HoeWear.Max);
	CanWater = InSaved.CanWater < 0 ? GetCanCapacity() : FMath::Min(InSaved.CanWater, GetCanCapacity());
	UpdateLoad();

	Selected.Tool = InSaved.SelectedTool;
	Selected.Seed = InSaved.SelectedTool == EFarmTool::Seeds ? FarmSave::ResolveCrop(InSaved.SelectedSeed) : nullptr;
	Selected.Item = InSaved.SelectedTool == EFarmTool::Placeable ? Cast<UPlaceableType>(FarmSave::ResolveItem(InSaved.SelectedItem)) : nullptr;
	ValidateSelection();
	return Dropped;
}

void UFarmerComponent::HandleNight(int32 InDay)
{
	// The clock still shows when the farmer went to bed; at its end, they never did. A stopped clock shows the
	// morning: a full night.
	const auto* World = GetWorld();
	const auto* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	RunNight(InDay, World ? World->GetSubsystem<UShippingSubsystem>() : nullptr, FarmCalendar::ToClockHour(DayCycle ? DayCycle->GetTimeOfDay01() : 0.f));
}
