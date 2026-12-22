// Edges of FFarmerNeeds the acceptance examples do not name: negative input counts as 0 everywhere,
// a refused spend changes nothing, Load clamps a save that asks for too much or too little, and a
// wet farmer who dries below the surcharge pays the plain cost again.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmerNeeds.h"
#include "Hunger.h"
#include "Stamina.h"

using namespace TileTestUtils;

namespace FarmerNeedsEdgesSpecPrivate
{
	// The negative input the rules must treat as 0. One list, every test reads it.
	inline constexpr int32 NegativeInput = -5;

	// Wetness is a float built by repeated addition; compare it loosely.
	inline constexpr float FarmerNeedsEdgesWetTolerance = 0.001f;
}

BEGIN_DEFINE_SPEC(FFarmerNeedsSpec, "ChillFarmGame.Farmer.FarmerNeeds.Edges", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmerNeedsSpec)

void FFarmerNeedsSpec::Define()
{
	using namespace FarmerNeedsEdgesSpecPrivate;

	Describe("The edges of the farmer's needs", [this]()
	{
		It("treats negative work, weather, meal and cost input as 0", [this]()
		{
			FFarmerNeeds Needs;
			Needs.Work(NegativeInput);
			TestEq(*this, TEXT("Hunger after negative hours"), Needs.GetHunger(), 0);

			Needs.Weather(static_cast<float>(NegativeInput), true);
			TestTrue(TEXT("Wetness after negative rain"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.f, FarmerNeedsEdgesWetTolerance));

			Needs.EatMeal(NegativeInput, false);
			TestEq(*this, TEXT("Stamina after a negative meal"), Needs.GetStamina(), Stamina::Max);
			TestEq(*this, TEXT("Hunger after a negative meal"), Needs.GetHunger(), 0);

			// A negative cost counts as 0, which Spend refuses; nothing changes.
			TestFalse(TEXT("A negative cost is not spent"), Needs.Spend(NegativeInput));
			TestEq(*this, TEXT("Stamina after a negative cost"), Needs.GetStamina(), Stamina::Max);
		});

		It("refuses nonpositive costs even when wet", [this]()
		{
			FFarmerNeeds Needs;
			Needs.Weather(30.f, true);
			TestFalse(TEXT("Negative"), Needs.Spend(NegativeInput));
			TestFalse(TEXT("Zero"), Needs.Spend(0));
			TestEq(*this, TEXT("No surcharge"), Needs.GetStamina(), Stamina::Max);
		});

		It("leaves all three values alone when a spend is refused", [this]()
		{
			// The effective cost is doubled while starving, so a cost below half a farmer's stamina
			// is refused while the stamina is low enough.
			FFarmerNeeds Needs;
			FFarmerNeedsSave Saved;
			Saved.Hunger = Hunger::StarveAt;
			Saved.Stamina = Stamina::Max / 2;
			Needs.Load(Saved);
			Needs.Weather(30.f, true);

			const int32 HungerBefore = Needs.GetHunger();
			const int32 StaminaBefore = Needs.GetStamina();
			TestFalse(TEXT("30 is doubled to 60 and plus 1 wet, past the 50 held"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina is untouched"), Needs.GetStamina(), StaminaBefore);
			TestEq(*this, TEXT("Hunger is untouched"), Needs.GetHunger(), HungerBefore);
			TestTrue(TEXT("Wetness is untouched"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.6f, FarmerNeedsEdgesWetTolerance));
		});

		It("clamps a save that asks for more or less than the rules allow", [this]()
		{
			FFarmerNeeds SaveSource;
			FFarmerNeeds Needs;
			FFarmerNeedsSave Saved;
			Saved.Hunger = Hunger::Max + 1;
			Saved.Stamina = Stamina::Max + 1;
			Saved.Wetness = 2.f;
			SaveSource.Load(Saved);
			Saved.Hunger = NegativeInput;
			Saved.Stamina = NegativeInput;
			Saved.Wetness = static_cast<float>(NegativeInput);
			Needs.Load(Saved);

			TestEq(*this, TEXT("Hunger clamps to Max"), SaveSource.GetHunger(), Hunger::Max);
			TestEq(*this, TEXT("Stamina clamps to Max"), SaveSource.GetStamina(), Stamina::Max);
			TestTrue(TEXT("Wetness clamps to 1"), SaveSource.GetWetness() == 1.f);
			TestEq(*this, TEXT("Hunger clamps to 0"), Needs.GetHunger(), 0);
			TestEq(*this, TEXT("Stamina clamps to 0"), Needs.GetStamina(), 0);
			TestTrue(TEXT("Wetness clamps to 0"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.f, FarmerNeedsEdgesWetTolerance));
		});

		It("charges the plain cost again once a wet farmer dries below the surcharge", [this]()
		{
			// 30 seconds of rain gives 0.6 wetness, at and above the surcharge mark.
			FFarmerNeeds Needs;
			Needs.Weather(30.f, true);
			TestTrue(TEXT("Wet spend"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina after a wet spend"), Needs.GetStamina(), Stamina::Max - 30 - 1);

			// 15 dry seconds take the wetness to 0.45, below the surcharge.
			Needs.Weather(15.f, false);
			TestTrue(TEXT("Spent"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina after a dry spend"), Needs.GetStamina(), Stamina::Max - 31 - 30);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
