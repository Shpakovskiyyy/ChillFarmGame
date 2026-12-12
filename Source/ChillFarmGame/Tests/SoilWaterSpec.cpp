// The water a tile of soil holds: adding it, losing it overnight, and how well it suits a crop.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SoilWater.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSoilWaterSpec, "ChillFarmGame.Farming.SoilWater", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSoilWaterSpec)

void FSoilWaterSpec::Define()
{
	Describe("Add", [this]()
	{
		It("stays between 0 and 100", [this]()
		{
			TestEq(*this, TEXT("Normal"), SoilWater::Add(50, 30), 80);
			TestEq(*this, TEXT("Full"), SoilWater::Add(90, 30), 100);
			TestEq(*this, TEXT("Negative amount"), SoilWater::Add(10, -30), 0);
		});
	});

	Describe("Evaporation", [this]()
	{
		It("depends on the soil", [this]()
		{
			TestEq(*this, TEXT("Sand"), SoilWater::GetEvaporation(ETileType::Sand, 0), 30);
			TestEq(*this, TEXT("Dirt"), SoilWater::GetEvaporation(ETileType::Dirt, 0), 15);
			TestEq(*this, TEXT("Farmland"), SoilWater::GetEvaporation(ETileType::Farmland, 0), 15);
			TestEq(*this, TEXT("Grass"), SoilWater::GetEvaporation(ETileType::Grass, 0), 12);
			TestEq(*this, TEXT("Rock"), SoilWater::GetEvaporation(ETileType::Rock, 0), 0);
			TestEq(*this, TEXT("Water"), SoilWater::GetEvaporation(ETileType::Water, 0), 0);
		});

		It("slows down on moist ground, rounding down", [this]()
		{
			TestEq(*this, TEXT("Wettest"), SoilWater::GetEvaporation(ETileType::Farmland, 100), 7);
			TestEq(*this, TEXT("Over 100"), SoilWater::GetEvaporation(ETileType::Farmland, 150), 7);
			TestEq(*this, TEXT("Below 0"), SoilWater::GetEvaporation(ETileType::Farmland, -5), 15);
			TestEq(*this, TEXT("Sand at 50"), SoilWater::GetEvaporation(ETileType::Sand, 50), 22);
			TestEq(*this, TEXT("Grass at 40"), SoilWater::GetEvaporation(ETileType::Grass, 40), 9);
		});

		It("takes the loss off the level and stops at 0", [this]()
		{
			TestEq(*this, TEXT("Farmland"), SoilWater::Evaporate(60, ETileType::Farmland, 0), 45);
			TestEq(*this, TEXT("Dry sand"), SoilWater::Evaporate(10, ETileType::Sand, 0), 0);
			TestEq(*this, TEXT("Rock keeps its level"), SoilWater::Evaporate(60, ETileType::Rock, 0), 60);
		});
	});

	Describe("Water factor", [this]()
	{
		It("is 1 inside the range and falls off on both sides", [this]()
		{
			const FSoilWaterRange Range;
			const auto Check = [this, &Range](int32 InLevel, float InExpected)
			{
				TestEqual(FString::Printf(TEXT("Level %d"), InLevel), SoilWater::GetWaterFactor(InLevel, Range), InExpected, 1.e-4f);
			};
			Check(0, 0.f);
			Check(20, 0.5f);
			Check(40, 1.f);
			Check(60, 1.f);
			Check(80, 1.f);
			Check(90, 0.5f);
			Check(100, 0.f);
		});

		It("has no upper side when the range reaches 100", [this]()
		{
			FSoilWaterRange Range;
			Range.Min = 50;
			Range.Max = 100;
			TestEqual(TEXT("Half"), SoilWater::GetWaterFactor(25, Range), 0.5f, 1.e-4f);
			TestEqual(TEXT("Full"), SoilWater::GetWaterFactor(100, Range), 1.f, 1.e-4f);
		});
	});
}

#endif
