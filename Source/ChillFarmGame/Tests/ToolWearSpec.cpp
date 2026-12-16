// Tool wear: durability counting, broken tools and the repair price.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ToolWear.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FToolWearSpec, "ChillFarmGame.Farmer.ToolWear", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FToolWearSpec)

void FToolWearSpec::Define()
{
	Describe("Use", [this]()
	{
		It("counts down a tool until it breaks, then nothing happens", [this]()
		{
			FToolWear Tool(3);
			TestEq(*this, TEXT("Max starts full"), Tool.Durability, 3);
			TestTrue(TEXT("First use"), Tool.Use());
			TestEq(*this, TEXT("2 left"), Tool.Durability, 2);
			TestTrue(TEXT("Second use"), Tool.Use());
			TestEq(*this, TEXT("1 left"), Tool.Durability, 1);
			TestEq(*this, TEXT("Repair price of 2 missing points"), Tool.RepairCost(), 20);
			TestTrue(TEXT("Third use"), Tool.Use());
			TestEq(*this, TEXT("0 left"), Tool.Durability, 0);
			TestTrue(TEXT("Broken"), Tool.IsBroken());
			TestFalse(TEXT("Use on a broken tool"), Tool.Use());
			TestEq(*this, TEXT("Still 0"), Tool.Durability, 0);
			TestEq(*this, TEXT("Repair price of 3 missing points"), Tool.RepairCost(), 30);
		});
	});

	Describe("Repair", [this]()
	{
		It("makes a broken tool full again", [this]()
		{
			FToolWear Tool(3);
			Tool.Use();
			Tool.Use();
			Tool.Use();
			TestEq(*this, TEXT("Broken before repair"), Tool.Durability, 0);
			TestEq(*this, TEXT("Price before repair"), Tool.RepairCost(), 30);
			Tool.Repair();
			TestEq(*this, TEXT("Full after repair"), Tool.Durability, 3);
			TestFalse(TEXT("Not broken after repair"), Tool.IsBroken());
			TestEq(*this, TEXT("Price after repair"), Tool.RepairCost(), 0);
		});
	});

	Describe("RepairCost", [this]()
	{
		It("prices every missing point at 10 gold", [this]()
		{
			FToolWear Tool(3);
			TestEq(*this, TEXT("Full costs nothing"), Tool.RepairCost(), 0);
			Tool.Use();
			TestEq(*this, TEXT("1 missing"), Tool.RepairCost(), 10);
			Tool.Use();
			TestEq(*this, TEXT("2 missing"), Tool.RepairCost(), 20);
			Tool.Use();
			TestEq(*this, TEXT("3 missing"), Tool.RepairCost(), 30);
		});
	});

	Describe("Constructor", [this]()
	{
		It("clamps Max to at least 1", [this]()
		{
			FToolWear Zero(0);
			TestEq(*this, TEXT("Max"), Zero.Max, 1);
			TestEq(*this, TEXT("Durability"), Zero.Durability, 1);
			TestFalse(TEXT("Not broken"), Zero.IsBroken());

			FToolWear Negative(-4);
			TestEq(*this, TEXT("Max"), Negative.Max, 1);
			TestEq(*this, TEXT("Durability"), Negative.Durability, 1);
			TestFalse(TEXT("Not broken"), Negative.IsBroken());
		});
	});
}

#endif
