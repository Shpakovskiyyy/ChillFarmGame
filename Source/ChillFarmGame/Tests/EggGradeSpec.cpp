// Egg grade and price: weight in grams to grade, grade to price.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "EggGrade.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FEggGradeSpec, "ChillFarmGame.Farming.EggGrade", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FEggGradeSpec)

void FEggGradeSpec::Define()
{
	Describe("Grade", [this]()
	{
		It("follows the weight thresholds", [this]()
		{
			TestEq(*this, TEXT("0 g"), EggGrade::Grade(0), 0);
			TestEq(*this, TEXT("44 g"), EggGrade::Grade(44), 0);
			TestEq(*this, TEXT("45 g"), EggGrade::Grade(45), 1);
			TestEq(*this, TEXT("54 g"), EggGrade::Grade(54), 1);
			TestEq(*this, TEXT("55 g"), EggGrade::Grade(55), 2);
			TestEq(*this, TEXT("64 g"), EggGrade::Grade(64), 2);
			TestEq(*this, TEXT("65 g"), EggGrade::Grade(65), 3);
		});

		It("counts a negative weight as 0", [this]()
		{
			TestEq(*this, TEXT("-10 g"), EggGrade::Grade(-10), 0);
			TestEq(*this, TEXT("-1 g"), EggGrade::Grade(-1), 0);
		});
	});

	Describe("Price", [this]()
	{
		It("prices an egg by its grade", [this]()
		{
			TestEq(*this, TEXT("50 g"), EggGrade::Price(50, false), 4);
			TestEq(*this, TEXT("70 g"), EggGrade::Price(70, false), 9);
			TestEq(*this, TEXT("0 g"), EggGrade::Price(0, false), 2);
			TestEq(*this, TEXT("45 g"), EggGrade::Price(45, false), 4);
			TestEq(*this, TEXT("55 g"), EggGrade::Price(55, false), 6);
			TestEq(*this, TEXT("65 g"), EggGrade::Price(65, false), 9);
		});

		It("doubles the price of a golden egg", [this]()
		{
			TestEq(*this, TEXT("70 g golden"), EggGrade::Price(70, true), 18);
			TestEq(*this, TEXT("0 g golden"), EggGrade::Price(0, true), 4);
		});

		It("counts a negative weight as 0", [this]()
		{
			TestEq(*this, TEXT("-10 g"), EggGrade::Price(-10, false), 2);
			TestEq(*this, TEXT("-10 g golden"), EggGrade::Price(-10, true), 4);
		});
	});
}

#endif
