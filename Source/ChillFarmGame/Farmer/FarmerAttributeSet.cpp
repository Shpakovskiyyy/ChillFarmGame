#include "FarmerAttributeSet.h"


UFarmerAttributeSet::UFarmerAttributeSet()
{
	InitMaxEnergy(100.f);
	InitEnergy(100.f);
	InitEnergyCostMultiplier(1.f);
	InitMoveSpeedMultiplier(1.f);
}

void UFarmerAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampValue(Attribute, NewValue);
}

void UFarmerAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampValue(Attribute, NewValue);
}

void UFarmerAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);

	// A lower maximum takes the energy above it away.
	if (Attribute == GetMaxEnergyAttribute() && GetEnergy() > NewValue) SetEnergy(NewValue);
}

void UFarmerAttributeSet::ClampValue(const FGameplayAttribute& InAttribute, float& InOutValue) const
{
	if (InAttribute == GetEnergyAttribute())
	{
		InOutValue = FMath::Clamp(InOutValue, 0.f, GetMaxEnergy());
	}
	else if (InAttribute == GetMaxEnergyAttribute())
	{
		InOutValue = FMath::Max(InOutValue, 1.f);
	}
	else if (InAttribute == GetEnergyCostMultiplierAttribute())
	{
		InOutValue = FMath::Clamp(InOutValue, 0.f, 10.f);
	}
	else if (InAttribute == GetMoveSpeedMultiplierAttribute())
	{
		InOutValue = FMath::Clamp(InOutValue, 0.1f, 3.f);
	}
}
