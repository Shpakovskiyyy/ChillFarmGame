// The farmer's stamina: spending, eating and the morning rest.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Stamina.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FStaminaSpec, "ChillFarmGame.Farmer.Stamina", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStaminaSpec)

void FStaminaSpec::Define()
{
	Describe("Spend", [this]()
	{
		It("takes the cost only when there is enough, and says whether it did", [this]()
		{
			int32 StaminaValue = 10;
			TestTrue(TEXT("10, spend 4"), Stamina::Spend(StaminaValue, 4));
			TestEq(*this, TEXT("left after 4"), StaminaValue, 6);

			TestFalse(TEXT("6, spend 7"), Stamina::Spend(StaminaValue, 7));
			TestEq(*this, TEXT("left after refused 7"), StaminaValue, 6);

			TestTrue(TEXT("6, spend 6"), Stamina::Spend(StaminaValue, 6));
			TestEq(*this, TEXT("left after 6"), StaminaValue, 0);

			TestTrue(TEXT("0, spend -5"), Stamina::Spend(StaminaValue, -5));
			TestEq(*this, TEXT("left after negative cost"), StaminaValue, 0);
		});
	});

	Describe("Eat", [this]()
	{
		It("adds up to Max", [this]()
		{
			int32 StaminaValue = 90;
			Stamina::Eat(StaminaValue, 25);
			TestEq(*this, TEXT("90 eat 25"), StaminaValue, Stamina::Max);
		});

		It("counts a negative amount as 0", [this]()
		{
			int32 StaminaValue = 20;
			Stamina::Eat(StaminaValue, -5);
			TestEq(*this, TEXT("20 eat -5"), StaminaValue, 20);
		});
	});

	Describe("GetMorningStamina", [this]()
	{
		It("drops with the bed hour", [this]()
		{
			TestEq(*this, TEXT("hour 22"), Stamina::GetMorningStamina(22.f), 100);
			TestEq(*this, TEXT("hour 24"), Stamina::GetMorningStamina(24.f), 100);
			TestEq(*this, TEXT("hour 24.5"), Stamina::GetMorningStamina(24.5f), 75);
			TestEq(*this, TEXT("hour 26"), Stamina::GetMorningStamina(26.f), 50);
		});
	});
}

#endif
