// Fruit trees and bushes that live for years: maturity and the fruit rhythm.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Perennials.h"

using namespace TileTestUtils;

using Perennials::FPerennialDef;

BEGIN_DEFINE_SPEC(FPerennialsSpec, "ChillFarmGame.Crops.Perennials", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPerennialsSpec)

void FPerennialsSpec::Define()
{
	Describe("IsMature", [this]()
	{
		It("flips on the day the plant reaches its maturity age", [this]()
		{
			const FPerennialDef Def;
			TestFalse(TEXT("Age 55"), Perennials::IsMature(55, Def));
			TestTrue(TEXT("Age 56"), Perennials::IsMature(56, Def));
			TestTrue(TEXT("Age past maturity"), Perennials::IsMature(1000, Def));
		});
	});

	Describe("AfterNight", [this]()
	{
		It("gains a fruit on the rhythm days of its season", [this]()
		{
			const FPerennialDef Def;
			TestEq(*this, TEXT("Autumn day 7, fruit 0"), Perennials::AfterNight(0, 56, 7, EFarmSeason::Autumn, Def), 1);
			TestEq(*this, TEXT("Autumn day 8, fruit 1"), Perennials::AfterNight(1, 56, 8, EFarmSeason::Autumn, Def), 1);
			TestEq(*this, TEXT("Autumn day 14, fruit 1"), Perennials::AfterNight(1, 56, 14, EFarmSeason::Autumn, Def), 2);
		});

		It("never passes MaxFruit", [this]()
		{
			const FPerennialDef Def;
			TestEq(*this, TEXT("Autumn day 28, fruit 3"), Perennials::AfterNight(3, 56, 28, EFarmSeason::Autumn, Def), 3);
			TestEq(*this, TEXT("Autumn day 28, fruit 2"), Perennials::AfterNight(2, 56, 28, EFarmSeason::Autumn, Def), 3);
		});

		It("drops all its fruit outside the fruit season", [this]()
		{
			const FPerennialDef Def;
			TestEq(*this, TEXT("Winter day 7, fruit 3"), Perennials::AfterNight(3, 56, 7, EFarmSeason::Winter, Def), 0);
		});

		It("keeps 0 fruit while immature, even on a rhythm day in season", [this]()
		{
			const FPerennialDef Def;
			TestEq(*this, TEXT("Autumn day 7, age 10"), Perennials::AfterNight(0, 10, 7, EFarmSeason::Autumn, Def), 0);
		});

		It("treats a DaysPerFruit below 1 as 1", [this]()
		{
			FPerennialDef Def;
			Def.DaysPerFruit = 0;
			TestEq(*this, TEXT("Autumn day 1, fruit 0"), Perennials::AfterNight(0, 56, 1, EFarmSeason::Autumn, Def), 1);
			Def.DaysPerFruit = -3;
			TestEq(*this, TEXT("Autumn day 27, fruit 0"), Perennials::AfterNight(0, 56, 27, EFarmSeason::Autumn, Def), 1);
		});
	});
}

#endif
