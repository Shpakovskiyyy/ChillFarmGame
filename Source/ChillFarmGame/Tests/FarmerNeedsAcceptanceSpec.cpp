// The farmer's hunger, stamina and wetness in one object: work makes you hungry, hunger and rain
// make effort cost more, meals restore, sleep resets the day. Plain state, no world, no level: one It
// per example that must hold, with the numbers the design fixes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FarmerNeeds.h"
#include "Hunger.h"
#include "MealEnergy.h"
#include "Stamina.h"

using namespace TileTestUtils;

namespace FarmerNeedsAcceptanceSpecPrivate
{
	// Wetness is a float built by repeated addition in Wetness::After; compare it loosely.
	inline constexpr float FarmerNeedsWetTolerance = 0.001f;

	// The states the examples start from are reached through Load, the one door that sets the three
	// values, so the rules stay the only way in.
	inline FFarmerNeeds MakeNeedsWith(int32 InHunger, int32 InStamina)
	{
		FFarmerNeeds Needs;
		FFarmerNeedsSave Saved;
		Saved.Hunger = InHunger;
		Saved.Stamina = InStamina;
		Needs.Load(Saved);
		return Needs;
	}
}

BEGIN_DEFINE_SPEC(FFarmerNeedsAcceptanceSpec, "ChillFarmGame.Farmer.FarmerNeeds", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFarmerNeedsAcceptanceSpec)

void FFarmerNeedsAcceptanceSpec::Define()
{
	using namespace FarmerNeedsAcceptanceSpecPrivate;

	Describe("The farmer's needs", [this]()
	{
		It("starts a new farmer at hunger 0, stamina 100 and dry", [this]()
		{
			const FFarmerNeeds Needs;
			TestEq(*this, TEXT("Hunger"), Needs.GetHunger(), 0);
			TestEq(*this, TEXT("Stamina"), Needs.GetStamina(), Stamina::Max);
			TestEq(*this, TEXT("Stamina is the full 100"), Needs.GetStamina(), 100);
			TestTrue(TEXT("Wetness"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.f, FarmerNeedsWetTolerance));
			TestFalse(TEXT("Not starving"), Needs.IsStarving());
		});

		It("works up hunger: 5 hours is 20, 20 hours is 80 and starving, 100 hours fills it", [this]()
		{
			FFarmerNeeds Fresh;
			Fresh.Work(5);
			TestEq(*this, TEXT("Hunger after 5 hours"), Fresh.GetHunger(), 20);

			FFarmerNeeds Working;
			Working.Work(20);
			TestEq(*this, TEXT("Hunger after 20 hours"), Working.GetHunger(), 80);
			TestTrue(TEXT("Starving at 80"), Working.IsStarving());

			FFarmerNeeds Overworked;
			Overworked.Work(100);
			TestEq(*this, TEXT("Hunger after 100 hours"), Overworked.GetHunger(), Hunger::Max);
		});

		It("spends the plain cost while fresh", [this]()
		{
			FFarmerNeeds Needs;
			TestTrue(TEXT("Spent"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina"), Needs.GetStamina(), 70);
		});

		It("pays twice the cost while starving", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(Hunger::StarveAt, Stamina::Max);
			TestTrue(TEXT("Spent"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina after a starving spend"), Needs.GetStamina(), 40);
		});

		It("pays one more while wet", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(0, Stamina::Max);
			Needs.Weather(30.f, true);
			TestTrue(TEXT("Wet"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.6f, FarmerNeedsWetTolerance));
			TestTrue(TEXT("Spent"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina after a wet spend"), Needs.GetStamina(), 69);
		});

		It("pays double and one more while starving and wet", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(Hunger::StarveAt, Stamina::Max);
			Needs.Weather(30.f, true);
			TestTrue(TEXT("Spent"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina after a starving, wet spend"), Needs.GetStamina(), 39);
		});

		It("refuses a cost it cannot pay and changes nothing", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(0, 10);
			TestFalse(TEXT("Not spent"), Needs.Spend(30));
			TestEq(*this, TEXT("Stamina is untouched"), Needs.GetStamina(), 10);
			TestEq(*this, TEXT("Hunger is untouched"), Needs.GetHunger(), 0);
			TestTrue(TEXT("Wetness is untouched"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.f, FarmerNeedsWetTolerance));
		});

		It("gets wet in the rain and dries in the calm", [this]()
		{
			FFarmerNeeds Needs;
			Needs.Weather(30.f, true);
			TestTrue(TEXT("Wetness after 30 seconds of rain"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.6f, FarmerNeedsWetTolerance));
			Needs.Weather(20.f, false);
			TestTrue(TEXT("Wetness after 20 dry seconds"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.4f, FarmerNeedsWetTolerance));
		});

		It("turns a meal into stamina and less hunger", [this]()
		{
			FFarmerNeeds Cooked = MakeNeedsWith(60, 10);
			Cooked.EatMeal(3, true);
			TestEq(*this, TEXT("Stamina after a cooked meal"), Cooked.GetStamina(), 70);
			TestEq(*this, TEXT("Hunger after a cooked meal"), Cooked.GetHunger(), 30);

			FFarmerNeeds Raw = MakeNeedsWith(60, 10);
			Raw.EatMeal(3, false);
			TestEq(*this, TEXT("Stamina after a raw meal"), Raw.GetStamina(), 40);
			TestEq(*this, TEXT("Hunger after a raw meal"), Raw.GetHunger(), 45);
		});

		It("caps stamina on a big meal and still lowers hunger by half the energy", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(Hunger::Max, 80);
			Needs.EatMeal(MealEnergy::MaxIngredients, true);
			TestEq(*this, TEXT("Stamina"), Needs.GetStamina(), Stamina::Max);
			TestEq(*this, TEXT("Hunger"), Needs.GetHunger(), 50);
		});

		It("wakes at full stamina and hungrier after sleeping at hour 22", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(40, 10);
			Needs.Weather(30.f, true);
			Needs.Sleep(22.f);
			TestEq(*this, TEXT("Stamina"), Needs.GetStamina(), Stamina::Max);
			TestEq(*this, TEXT("Hunger"), Needs.GetHunger(), 48);
			TestTrue(TEXT("Wetness"), FMath::IsNearlyEqual(Needs.GetWetness(), 0.f, FarmerNeedsWetTolerance));
		});

		It("wakes with halved stamina after sleeping starving", [this]()
		{
			FFarmerNeeds Needs = MakeNeedsWith(Hunger::StarveAt, Stamina::Max);
			Needs.Sleep(22.f);
			TestEq(*this, TEXT("Stamina"), Needs.GetStamina(), Stamina::Max / 2);
			TestEq(*this, TEXT("Hunger"), Needs.GetHunger(), 88);
		});

		It("gives the morning stamina the sleep rule says at hour 26", [this]()
		{
			const int32 Expected = Stamina::GetMorningStamina(26.f);
			TestTrue(TEXT("Hour 26 is less than a full rest"), Expected < Stamina::Max);

			const FFarmerNeeds Needs;
			FFarmerNeeds Slept = Needs;
			Slept.Sleep(26.f);
			TestEq(*this, TEXT("Stamina after sleeping past 26"), Slept.GetStamina(), Expected);
		});

		It("saves and loads into a new farmer with the same three values", [this]()
		{
			FFarmerNeeds Played = MakeNeedsWith(Hunger::StarveAt, 30);
			Played.Weather(30.f, true);
			Played.Work(5);
			TestEq(*this, TEXT("Hunger before the trip"), Played.GetHunger(), Hunger::Max);

			const FFarmerNeedsSave Saved = Played.Save();
			FFarmerNeeds Loaded;
			Loaded.Load(Saved);
			TestEq(*this, TEXT("Hunger"), Loaded.GetHunger(), Played.GetHunger());
			TestEq(*this, TEXT("Stamina"), Loaded.GetStamina(), Played.GetStamina());
			TestTrue(TEXT("Wetness"), FMath::IsNearlyEqual(Loaded.GetWetness(), Played.GetWetness(), FarmerNeedsWetTolerance));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
