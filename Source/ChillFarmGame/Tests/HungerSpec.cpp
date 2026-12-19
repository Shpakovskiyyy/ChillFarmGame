// The farmer's hunger rule.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Hunger.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FHungerSpec, "ChillFarmGame.Farmer.Hunger", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHungerSpec)

void FHungerSpec::Define()
{
	Describe("After", [this]()
	{
		It("raises hunger by 4 per hour", [this]()
		{
			TestEq(*this, TEXT("no hours"), Hunger::After(0, 0), 0);
			TestEq(*this, TEXT("5 hours from 0"), Hunger::After(0, 5), 20);
			TestEq(*this, TEXT("capped at Max"), Hunger::After(90, 10), 100);
			TestEq(*this, TEXT("negative hours count as 0"), Hunger::After(50, -2), 50);
			TestEq(*this, TEXT("negative hunger counts as 0"), Hunger::After(-10, 5), 20);
			TestEq(*this, TEXT("negative hunger and hours"), Hunger::After(-10, -5), 0);
		});
	});

	Describe("Eat", [this]()
	{
		It("lowers hunger by the food eaten", [this]()
		{
			TestEq(*this, TEXT("no food"), Hunger::Eat(50, 0), 50);
			TestEq(*this, TEXT("30 food from 50"), Hunger::Eat(50, 30), 20);
			TestEq(*this, TEXT("never below 0"), Hunger::Eat(10, 30), 0);
			TestEq(*this, TEXT("negative food counts as 0"), Hunger::Eat(50, -5), 50);
			TestEq(*this, TEXT("negative hunger counts as 0"), Hunger::Eat(-10, 30), 0);
			TestEq(*this, TEXT("negative hunger and food"), Hunger::Eat(-10, -5), 0);
		});
	});

	Describe("IsStarving", [this]()
	{
		It("is true from StarveAt", [this]()
		{
			TestFalse(TEXT("just below"), Hunger::IsStarving(Hunger::StarveAt - 1));
			TestTrue(TEXT("at the mark"), Hunger::IsStarving(Hunger::StarveAt));
			TestTrue(TEXT("above"), Hunger::IsStarving(Hunger::Max));
			TestFalse(TEXT("negative hunger"), Hunger::IsStarving(-1));
		});
	});
}

#endif
