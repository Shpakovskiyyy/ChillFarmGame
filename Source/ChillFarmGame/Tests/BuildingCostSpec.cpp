// What an upgrade to the next tier costs.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BuildingCost.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBuildingCostSpec, "ChillFarmGame.Farming.BuildingCost", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBuildingCostSpec)

void FBuildingCostSpec::Define()
{
	Describe("Gold", [this]()
	{
		It("costs 1000, 3000 and 10000 for tiers 1, 2 and 3", [this]()
		{
			TestEq(*this, TEXT("Tier 1"), BuildingCost::Gold(1), 1000);
			TestEq(*this, TEXT("Tier 2"), BuildingCost::Gold(2), 3000);
			TestEq(*this, TEXT("Tier 3"), BuildingCost::Gold(3), 10000);
		});

		It("gives -1 for a tier that does not exist", [this]()
		{
			TestEq(*this, TEXT("Tier 0"), BuildingCost::Gold(0), -1);
			TestEq(*this, TEXT("Tier 4"), BuildingCost::Gold(4), -1);
			TestEq(*this, TEXT("Tier -1"), BuildingCost::Gold(-1), -1);
		});
	});

	Describe("Wood", [this]()
	{
		It("costs 150, 300 and 500 wood for tiers 1, 2 and 3", [this]()
		{
			TestEq(*this, TEXT("Tier 1"), BuildingCost::Wood(1), 150);
			TestEq(*this, TEXT("Tier 2"), BuildingCost::Wood(2), 300);
			TestEq(*this, TEXT("Tier 3"), BuildingCost::Wood(3), 500);
		});

		It("gives -1 for a tier that does not exist", [this]()
		{
			TestEq(*this, TEXT("Tier 0"), BuildingCost::Wood(0), -1);
			TestEq(*this, TEXT("Tier 4"), BuildingCost::Wood(4), -1);
		});
	});

	Describe("CanAfford", [this]()
	{
		It("is true only when both costs are covered", [this]()
		{
			TestTrue(TEXT("Tier 2 exactly"), BuildingCost::CanAfford(2, 3000, 300));
			TestFalse(TEXT("Gold one short"), BuildingCost::CanAfford(2, 2999, 300));
			TestFalse(TEXT("Wood one short"), BuildingCost::CanAfford(2, 3000, 299));
			TestTrue(TEXT("Tier 3 with plenty"), BuildingCost::CanAfford(3, 20000, 500));
		});

		It("is false for a tier that does not exist", [this]()
		{
			TestFalse(TEXT("Tier 4 with plenty"), BuildingCost::CanAfford(4, 99999, 999));
		});
	});
}

#endif
