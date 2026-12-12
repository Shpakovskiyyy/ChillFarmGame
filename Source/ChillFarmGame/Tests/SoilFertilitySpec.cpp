// What crops do to the fertility of a tile: drain it, restore it, compost it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SoilFertility.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FSoilFertilitySpec, "ChillFarmGame.Farming.SoilFertility", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSoilFertilitySpec)

void FSoilFertilitySpec::Define()
{
	Describe("Growth night", [this]()
	{
		It("has a change per demand", [this]()
		{
			TestEq(*this, TEXT("Light"), SoilFertility::GetNightChange(ECropDemand::Light), -1);
			TestEq(*this, TEXT("Hungry"), SoilFertility::GetNightChange(ECropDemand::Hungry), -3);
			TestEq(*this, TEXT("Restoring"), SoilFertility::GetNightChange(ECropDemand::Restoring), 2);
		});

		It("drains and restores", [this]()
		{
			TestEq(*this, TEXT("Hungry"), SoilFertility::AfterGrowthNight(50, ECropDemand::Hungry, 100), 47);
			TestEq(*this, TEXT("Light"), SoilFertility::AfterGrowthNight(50, ECropDemand::Light, 100), 49);
			TestEq(*this, TEXT("Restoring"), SoilFertility::AfterGrowthNight(50, ECropDemand::Restoring, 100), 52);
			TestEq(*this, TEXT("Stops at 0"), SoilFertility::AfterGrowthNight(2, ECropDemand::Hungry, 100), 0);
			TestEq(*this, TEXT("Stops at 100"), SoilFertility::AfterGrowthNight(99, ECropDemand::Restoring, 100), 100);
		});

		It("holds restoring at the cap but never lowers a tile above it", [this]()
		{
			TestEq(*this, TEXT("Reaches the cap"), SoilFertility::AfterGrowthNight(50, ECropDemand::Restoring, 51), 51);
			TestEq(*this, TEXT("Above the cap"), SoilFertility::AfterGrowthNight(60, ECropDemand::Restoring, 50), 60);
			TestEq(*this, TEXT("Draining ignores the cap"), SoilFertility::AfterGrowthNight(60, ECropDemand::Hungry, 50), 57);
		});

		It("clamps its input", [this]()
		{
			TestEq(*this, TEXT("Too high"), SoilFertility::AfterGrowthNight(150, ECropDemand::Light, 100), 99);
			TestEq(*this, TEXT("Negative"), SoilFertility::AfterGrowthNight(-10, ECropDemand::Restoring, 100), 2);
		});
	});

	Describe("Compost", [this]()
	{
		It("adds fertility up to the cap", [this]()
		{
			TestEq(*this, TEXT("Normal"), SoilFertility::AfterCompost(50, 100), 60);
			TestEq(*this, TEXT("Stops at 100"), SoilFertility::AfterCompost(95, 100), 100);
			TestEq(*this, TEXT("Stops at the cap"), SoilFertility::AfterCompost(55, 60), 60);
			TestEq(*this, TEXT("Above the cap"), SoilFertility::AfterCompost(70, 60), 70);
		});
	});
}

#endif
