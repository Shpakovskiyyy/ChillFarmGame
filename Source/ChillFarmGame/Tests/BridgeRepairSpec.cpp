// What a bridge repair costs.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BridgeRepair.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBridgeRepairSpec, "ChillFarmGame.Farming.BridgeRepair", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBridgeRepairSpec)

void FBridgeRepairSpec::Define()
{
	Describe("Wood", [this]()
	{
		It("is damage / 5 rounded up, on clamped damage", [this]()
		{
			TestEq(*this, TEXT("No damage"), BridgeRepair::Wood(0), 0);
			TestEq(*this, TEXT("1"), BridgeRepair::Wood(1), 1);
			TestEq(*this, TEXT("5"), BridgeRepair::Wood(5), 1);
			TestEq(*this, TEXT("6"), BridgeRepair::Wood(6), 2);
			TestEq(*this, TEXT("100"), BridgeRepair::Wood(100), 20);
			TestEq(*this, TEXT("Over 100 clamps to 20"), BridgeRepair::Wood(150), 20);
			TestEq(*this, TEXT("Negative clamps to 0"), BridgeRepair::Wood(-4), 0);
		});
	});

	Describe("Stone", [this]()
	{
		It("is damage / 20 rounded up, on clamped damage", [this]()
		{
			TestEq(*this, TEXT("1"), BridgeRepair::Stone(1), 1);
			TestEq(*this, TEXT("20"), BridgeRepair::Stone(20), 1);
			TestEq(*this, TEXT("21"), BridgeRepair::Stone(21), 2);
			TestEq(*this, TEXT("100"), BridgeRepair::Stone(100), 5);
			TestEq(*this, TEXT("Negative clamps to 0"), BridgeRepair::Stone(-4), 0);
		});
	});
}

#endif
