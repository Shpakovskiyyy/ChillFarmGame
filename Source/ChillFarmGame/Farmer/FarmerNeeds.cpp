#include "FarmerNeeds.h"

#include "Hunger.h"
#include "MealEnergy.h"
#include "Stamina.h"
#include "Wetness.h"

namespace FarmerNeedsRules
{
	int32 EffectiveCost(int32 InCost, int32 InHunger, float InWetness)
	{
		if (InCost <= 0) return 0;
		int64 Cost = InCost;
		if (Hunger::IsStarving(InHunger)) Cost *= StarvingCostMultiplier;
		if (InWetness >= WetSurchargeAt) Cost += WetSurcharge;
		return static_cast<int32>(FMath::Min<int64>(Cost, MAX_int32));
	}
}

void FFarmerNeeds::Work(int32 InHours)
{
	HungerValue = Hunger::After(HungerValue, InHours);
}

void FFarmerNeeds::Weather(float InSeconds, bool bRain)
{
	WetnessValue = Wetness::After(WetnessValue, InSeconds, bRain);
}

bool FFarmerNeeds::Spend(int32 InCost)
{
	const int32 Cost = FarmerNeedsRules::EffectiveCost(InCost, HungerValue, WetnessValue);
	if (Cost <= 0 || StaminaValue < Cost) return false;

	StaminaValue -= Cost;
	return true;
}

void FFarmerNeeds::EatMeal(int32 InIngredients, bool bCooked)
{
	const int32 Energy = MealEnergy::Energy(InIngredients, bCooked);
	Stamina::Eat(StaminaValue, Energy);

	// Hunger drops by half of the energy, rounded down: integer division of a value the meal rules
	// never make negative.
	HungerValue = Hunger::Eat(HungerValue, Energy / 2);
}

void FFarmerNeeds::Sleep(float InBedHour)
{
	// The starving check reads the hunger of going to bed, before the sleep's own hours are added.
	int32 Morning = Stamina::GetMorningStamina(InBedHour);
	if (Hunger::IsStarving(HungerValue)) Morning /= 2;

	HungerValue = Hunger::After(HungerValue, FarmerNeedsRules::SleepHungerHours);
	StaminaValue = Morning;
	WetnessValue = 0.f;
}

FFarmerNeedsSave FFarmerNeeds::Save() const
{
	FFarmerNeedsSave Saved;
	Saved.Hunger = HungerValue;
	Saved.Stamina = StaminaValue;
	Saved.Wetness = WetnessValue;
	return Saved;
}

void FFarmerNeeds::Load(const FFarmerNeedsSave& InSave)
{
	HungerValue = FMath::Clamp(InSave.Hunger, 0, Hunger::Max);
	StaminaValue = FMath::Clamp(InSave.Stamina, 0, Stamina::Max);
	WetnessValue = FMath::Clamp(InSave.Wetness, 0.f, 1.f);
}
