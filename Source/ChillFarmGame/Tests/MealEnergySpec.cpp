// Energy a meal gives the farmer.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MealEnergy.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMealEnergySpec, "ChillFarmGame.Farmer.MealEnergy", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMealEnergySpec)

void FMealEnergySpec::Define()
{
	Describe("Energy", [this]()
	{
		It("gives nothing for no ingredients, cooked or not", [this]()
		{
			TestEq(*this, TEXT("0 raw"), MealEnergy::Energy(0, false), 0);
			TestEq(*this, TEXT("0 cooked"), MealEnergy::Energy(0, true), 0);
		});

		It("is ten per ingredient, cooked doubles it", [this]()
		{
			TestEq(*this, TEXT("2 raw"), MealEnergy::Energy(2, false), 20);
			TestEq(*this, TEXT("2 cooked"), MealEnergy::Energy(2, true), 40);
			TestEq(*this, TEXT("5 raw"), MealEnergy::Energy(5, false), 50);
			TestEq(*this, TEXT("5 cooked"), MealEnergy::Energy(5, true), 100);
		});

		It("clamps the ingredient count to 0..5", [this]()
		{
			TestEq(*this, TEXT("-1 raw clamps to 0"), MealEnergy::Energy(-1, false), 0);
			TestEq(*this, TEXT("-1 cooked clamps to 0"), MealEnergy::Energy(-1, true), 0);
			TestEq(*this, TEXT("9 cooked clamps to 5"), MealEnergy::Energy(9, true), 100);
			TestEq(*this, TEXT("9 raw clamps to 5"), MealEnergy::Energy(9, false), 50);
		});
	});
}

#endif
