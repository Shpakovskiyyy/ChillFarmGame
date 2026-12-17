#include "FarmerEffects.h"

#include "FarmerAttributeSet.h"
#include "FarmerTags.h"

#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"


UFarmerEnergyEffect::UFarmerEnergyEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat Amount;
	Amount.DataTag = FarmerTags::Data_Energy;

	auto& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UFarmerAttributeSet::GetEnergyAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
}


UFarmerSpeedEffect::UFarmerSpeedEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	FSetByCallerFloat Factor;
	Factor.DataTag = FarmerTags::Data_MoveSpeed;

	auto& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute();
	Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Factor);
}


UFarmerEffect::UFarmerEffect()
{
	// The length itself is set on each application, from Hours and the length of the day.
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
}

void UFarmerEffect::AddMultiplier(const FGameplayAttribute& InAttribute, float InFactor)
{
	auto& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = InAttribute;
	// The plain multiply adds its factors up: 0.9 and 0.8 would give 0.7.
	Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(InFactor));
}

void UFarmerEffect::GrantTag(const FGameplayTag& InTag)
{
	// Not FindOrAddComponent: that makes an unnamed object, which asserts in a constructor.
	auto* Tags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("GrantedTags"));
	GEComponents.Add(Tags);

	// The effect keeps its own copy of the tags and only collects it when loaded from an asset, which a
	// C++ class is not. This fills it now.
	FInheritedTagContainer Granted;
	Granted.AddTag(InTag);
	Tags->SetAndApplyTargetTagChanges(Granted);
}


UFarmerEffect_Tired::UFarmerEffect_Tired()
{
	// From waking up at 6:00 until noon.
	Hours = 6.f;
	AddMultiplier(UFarmerAttributeSet::GetEnergyCostMultiplierAttribute(), 1.25f);
	AddMultiplier(UFarmerAttributeSet::GetMoveSpeedMultiplierAttribute(), 0.9f);
	GrantTag(FarmerTags::State_Tired);
}
