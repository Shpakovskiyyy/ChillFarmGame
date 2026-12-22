#pragma once

#include "CoreMinimal.h"

#include "Hunger.h"
#include "Stamina.h"

// What the farmer's own state adds on top of the rule namespaces (Hunger, MealEnergy, Wetness,
// Stamina): the surcharges effort pays and the hunger a night's sleep costs. The rules stay where
// they are; nothing here repeats a number they own.
namespace FarmerNeedsRules
{
	// A starving farmer pays this many times the cost of a task.
	inline constexpr int32 StarvingCostMultiplier = 2;

	// Wetness at and above this makes effort cost more.
	inline constexpr float WetSurchargeAt = 0.5f;

	// What that wetness adds to the cost.
	inline constexpr int32 WetSurcharge = 1;

	// Hours of hunger a night's sleep adds.
	inline constexpr int32 SleepHungerHours = 2;

	// What a task costs the farmer: InCost doubled while starving, then plus WetSurcharge while
	// wet. Nonpositive costs stay at 0 even when wet.
	CHILLFARMGAME_API int32 EffectiveCost(int32 InCost, int32 InHunger, float InWetness);
}


// The saved needs. Plain and forward compatible: every field has a default, so a save without one of
// them still loads.
struct CHILLFARMGAME_API FFarmerNeedsSave
{
	int32 Hunger = 0;

	// Globally qualified: a member named Stamina would otherwise hide the Stamina namespace.
	int32 Stamina = ::Stamina::Max;

	float Wetness = 0.f;
};


// The farmer's hunger, stamina and wetness in one object. Plain state, no world and no level: the
// five actions apply the rule namespaces and hold the result. Hunger and stamina are whole numbers,
// wetness is 0 (dry) to 1 (soaked). Load is the one door that sets the values from outside.
struct CHILLFARMGAME_API FFarmerNeeds
{
	FFarmerNeeds() = default;

	// Work raises hunger by Hunger::PerHour per hour. Negative hours count as 0.
	void Work(int32 InHours);

	// A stretch of weather: rain soaks, dry air dries off (Wetness::After).
	void Weather(float InSeconds, bool bRain);

	// Pays for a task with stamina. The cost is FarmerNeedsRules::EffectiveCost. Fails (returns
	// false, nothing changes) when that cost is 0 or less or more than the stamina held, the same
	// answer FWallet::Spend gives.
	bool Spend(int32 InCost);

	// Eats a meal: the energy becomes stamina (Stamina::Eat) and lowers hunger by half of it.
	void EatMeal(int32 InIngredients, bool bCooked);

	// A night in bed. Morning stamina is Stamina::GetMorningStamina of the hour slept, halved when
	// the farmer is starving as they go to bed; then hunger rises by SleepHungerHours hours and the
	// farmer is dry.
	void Sleep(float InBedHour);

	int32 GetHunger() const { return HungerValue; }
	int32 GetStamina() const { return StaminaValue; }
	float GetWetness() const { return WetnessValue; }
	bool IsStarving() const { return Hunger::IsStarving(HungerValue); }

	// The three values, for the save system.
	FFarmerNeedsSave Save() const;

	// Takes the three values from a save, each clamped to what the rules allow: hunger 0..Hunger::Max,
	// stamina 0..Stamina::Max, wetness 0..1.
	void Load(const FFarmerNeedsSave& InSave);

private:
	int32 HungerValue = 0;
	int32 StaminaValue = Stamina::Max;
	float WetnessValue = 0.f;
};
