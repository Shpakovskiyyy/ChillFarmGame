#include "FarmerComponent.h"

#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerAbility.h"
#include "FarmerAttributeSet.h"
#include "FarmerEffects.h"
#include "FarmerRules.h"
#include "FarmerTags.h"
#include "FarmSaveGame.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarmer, Log, All);


namespace FarmerComponentPrivate
{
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
	Money = StartingMoney;
}

void UFarmerComponent::BeginPlay()
{
	Super::BeginPlay();

	if (auto* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->SetNumericAttributeBase(UFarmerAttributeSet::GetMaxEnergyAttribute(), MaxEnergy);
		UFarmActionAbility::GiveAll(*AbilitySystem);
	}
	RefillEnergy();
	if (Inventory.IsEmpty()) GiveStartingKit();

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

int32 UFarmerComponent::AddItem(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	return Inventory.Add(InKind, InCrop, InCount);
}

bool UFarmerComponent::RemoveItem(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	const auto bRemoved = Inventory.Remove(InKind, InCrop, InCount);
	if (bRemoved) ValidateSelection();
	return bRemoved;
}

void UFarmerComponent::GiveStartingKit()
{
	Inventory.Add(EItemKind::Seed, GetStartingSeedCrop(), StartingSeedCount);
	Money = StartingMoney;
}

bool UFarmerComponent::TrySpend(int32 InAmount)
{
	if (InAmount < 0 || Money < InAmount) return false;
	Money -= InAmount;
	return true;
}

void UFarmerComponent::RunNight(UShippingSubsystem* InShipping, bool bInClockRanOut)
{
	LastNightPayout = InShipping ? InShipping->SellAll() : FShippingPayout();
	AddMoney(LastNightPayout.Total);

	// The clock jumps over the night and the effects' timers do not, so they are ended here.
	RemoveEffects();
	RefillEnergy();
	if (bInClockRanOut) ApplyEffect(UFarmerEffect_Tired::StaticClass());
}

const UCropType* UFarmerComponent::GetStartingSeedCrop() const
{
	// The placeholder crop (the class defaults of UCropType) keeps the loop playable before any crop
	// asset exists.
	return StartingSeedCrop ? StartingSeedCrop.Get() : GetDefault<UCropType>();
}

TArray<FFarmToolSlot> UFarmerComponent::GetToolSlots() const
{
	TArray<FFarmToolSlot> Slots;
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Hand));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Hoe));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::WateringCan));
	for (const auto* Crop : Inventory.GetSeedCrops()) Slots.Add(FFarmToolSlot::MakeSeeds(Crop));
	return Slots;
}

void UFarmerComponent::SelectSlot(const FFarmToolSlot& InSlot)
{
	Selected = InSlot;
	ValidateSelection();
}

void UFarmerComponent::ValidateSelection()
{
	if (Selected.Tool != EFarmTool::Seeds || Inventory.Has(EItemKind::Seed, Selected.Seed)) return;

	Selected = FFarmToolSlot::MakeTool(EFarmTool::Hand);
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
		case TileFarming::EFarmAction::Till:    Base = TillCost;    break;
		case TileFarming::EFarmAction::Water:   Base = WaterCost;   break;
		case TileFarming::EFarmAction::Plant:   Base = PlantCost;   break;
		case TileFarming::EFarmAction::Harvest: Base = HarvestCost; break;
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

FFarmActionResult UFarmerComponent::DoFarmAction(TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
{
	auto* AbilitySystem = GetAbilitySystem();
	return AbilitySystem ? UFarmActionAbility::Run(*AbilitySystem, InAction, InTile, InSlot) : FFarmActionResult();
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
	OutSaved.Money = Money;
	OutSaved.SelectedTool = Selected.Tool;
	OutSaved.SelectedSeed = Selected.Seed ? FSoftObjectPath(Selected.Seed.Get()) : FSoftObjectPath();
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
	if (InSaved.Money >= 0) Money = InSaved.Money;

	Selected.Tool = InSaved.SelectedTool;
	Selected.Seed = InSaved.SelectedTool == EFarmTool::Seeds ? FarmSave::ResolveCrop(InSaved.SelectedSeed) : nullptr;
	ValidateSelection();
	return Dropped;
}

void UFarmerComponent::HandleNight(int32 InDay)
{
	// The clock still shows when the farmer went to bed; at its end, they never did.
	const auto* World = GetWorld();
	const auto* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	RunNight(World ? World->GetSubsystem<UShippingSubsystem>() : nullptr, DayCycle && DayCycle->GetTimeOfDay01() >= 1.f);
}
