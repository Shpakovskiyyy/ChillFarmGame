// What a tool upgrade costs and how many tiles one use works.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ToolUpgrade.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FToolUpgradeSpec, "ChillFarmGame.Farmer.ToolUpgrade", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FToolUpgradeSpec)

void FToolUpgradeSpec::Define()
{
	Describe("GetNextCost", [this]()
	{
		It("rises by level and is 0 at the top", [this]()
		{
			TestEq(*this, TEXT("Level 0"), ToolUpgrade::GetNextCost(0), 500);
			TestEq(*this, TEXT("Level 1"), ToolUpgrade::GetNextCost(1), 1500);
			TestEq(*this, TEXT("Level 2"), ToolUpgrade::GetNextCost(2), 4000);
			TestEq(*this, TEXT("Level 3"), ToolUpgrade::GetNextCost(3), 0);
		});

		It("clamps levels outside 0..3", [this]()
		{
			TestEq(*this, TEXT("Below 0"), ToolUpgrade::GetNextCost(-1), 500);
			TestEq(*this, TEXT("Above 3"), ToolUpgrade::GetNextCost(9), 0);
		});
	});

	Describe("GetTileCount", [this]()
	{
		It("grows with the level", [this]()
		{
			TestEq(*this, TEXT("Level 0"), ToolUpgrade::GetTileCount(0), 1);
			TestEq(*this, TEXT("Level 1"), ToolUpgrade::GetTileCount(1), 3);
			TestEq(*this, TEXT("Level 2"), ToolUpgrade::GetTileCount(2), 5);
			TestEq(*this, TEXT("Level 3"), ToolUpgrade::GetTileCount(3), 9);
		});

		It("clamps levels outside 0..3", [this]()
		{
			TestEq(*this, TEXT("Below 0"), ToolUpgrade::GetTileCount(-1), 1);
			TestEq(*this, TEXT("Above 3"), ToolUpgrade::GetTileCount(9), 9);
		});
	});
}

#endif
